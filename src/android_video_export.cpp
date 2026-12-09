#include "video_export.hpp"
#include "project_input.hpp"
#include "renderer.hpp"
#include "scene_files.hpp"

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <android/native_window.h>
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaMuxer.h>
#include <unistd.h>
#include <chrono>
#include <cmath>

namespace {
void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

// Encode into private storage so a failed render never streams a partial movie to a provider.
struct StagedMovie {
    std::string path;
    int fd;
    StagedMovie() {
        const auto* storage = SDL_GetAndroidInternalStoragePath();
        require(storage != nullptr,"Cannot access movie staging directory");
        path = (fs::path(storage) / "movie-XXXXXX").string();
        fd = mkstemp(path.data());
        require(fd >= 0,"Cannot create temporary movie");
    }
    ~StagedMovie() { close(fd); unlink(path.c_str()); }
};

struct EncoderSurface {
    EGLDisplay display;
    EGLContext context = EGL_NO_CONTEXT;
    EGLSurface surface = EGL_NO_SURFACE;
    PFNEGLPRESENTATIONTIMEANDROIDPROC timestamp = nullptr;

    void open(ANativeWindow* window) {
        const EGLint attributes[] = {EGL_SURFACE_TYPE,EGL_WINDOW_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES3_BIT_KHR,
            EGL_RECORDABLE_ANDROID,EGL_TRUE,EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_DEPTH_SIZE,16,EGL_NONE};
        EGLConfig config;
        EGLint count;
        require(eglChooseConfig(display,attributes,&config,1,&count) && count,"No GLES encoder surface available");
        const EGLint version[] = {EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};
        context = eglCreateContext(display,config,EGL_NO_CONTEXT,version);
        surface = eglCreateWindowSurface(display,config,window,nullptr);
        require(context != EGL_NO_CONTEXT && surface != EGL_NO_SURFACE &&
                eglMakeCurrent(display,surface,surface,context),"Cannot initialize movie renderer");
        timestamp = reinterpret_cast<PFNEGLPRESENTATIONTIMEANDROIDPROC>(eglGetProcAddress("eglPresentationTimeANDROID"));
        require(timestamp != nullptr,"Movie timestamps unavailable");
    }
    ~EncoderSurface() {
        eglMakeCurrent(display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);
        if (surface != EGL_NO_SURFACE) eglDestroySurface(display,surface);
        if (context != EGL_NO_CONTEXT) eglDestroyContext(display,context);
        eglReleaseThread();
    }
};

void encodeMovie(EGLDisplay display, const fs::path& path, const fs::path& destination) {
    auto scene = Scene::load(path);
    StagedMovie staged;
    constexpr char mime[] = "video/avc";
    std::unique_ptr<AMediaCodec,decltype(&AMediaCodec_delete)> codec(AMediaCodec_createEncoderByType(mime),AMediaCodec_delete);
    std::unique_ptr<AMediaFormat,decltype(&AMediaFormat_delete)> format(AMediaFormat_new(),AMediaFormat_delete);
    require(codec && format,"H.264 encoder unavailable");
    AMediaFormat_setString(format.get(),"mime",mime);
    AMediaFormat_setInt32(format.get(),"width",scene.width + scene.width%2);
    AMediaFormat_setInt32(format.get(),"height",scene.height + scene.height%2);
    AMediaFormat_setFloat(format.get(),"frame-rate",float(scene.fps));
    AMediaFormat_setInt32(format.get(),"bitrate",int(std::clamp(scene.width * double(scene.height) * scene.fps * .18,256000.,50000000.)));
    AMediaFormat_setInt32(format.get(),"i-frame-interval",1);
    constexpr int surfaceColorFormat = 0x7f000789; // MediaCodecInfo.CodecCapabilities.COLOR_FormatSurface
    AMediaFormat_setInt32(format.get(),"color-format",surfaceColorFormat);
    constexpr int constrainedBaseline = 0x10000; // MediaCodecInfo.CodecProfileLevel.AVCProfileConstrainedBaseline
    AMediaFormat_setInt32(format.get(),"profile",constrainedBaseline);
    require(AMediaCodec_configure(codec.get(),format.get(),nullptr,nullptr,AMEDIACODEC_CONFIGURE_FLAG_ENCODE) == AMEDIA_OK,
            "Encoder does not support this movie size or frame rate");
    ANativeWindow* rawWindow = nullptr;
    require(AMediaCodec_createInputSurface(codec.get(),&rawWindow) == AMEDIA_OK,"Cannot create encoder input");
    std::unique_ptr<ANativeWindow,decltype(&ANativeWindow_release)> window(rawWindow,ANativeWindow_release);
    EncoderSurface target{display};
    target.open(window.get());
    require(AMediaCodec_start(codec.get()) == AMEDIA_OK,"Cannot start H.264 encoder");
    std::unique_ptr<AMediaMuxer,decltype(&AMediaMuxer_delete)> muxer(
        AMediaMuxer_new(staged.fd,AMEDIAMUXER_OUTPUT_FORMAT_MPEG_4),AMediaMuxer_delete);
    require(bool(muxer),"Cannot create MP4 container");
    ssize_t track = -1;
    auto drain = [&](bool finishing) {
        auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        for (;;) {
            AMediaCodecBufferInfo info{};
            const auto index = AMediaCodec_dequeueOutputBuffer(codec.get(),&info,finishing ? 10000 : 0);
            if (index == AMEDIACODEC_INFO_TRY_AGAIN_LATER) {
                if (!finishing) return;
                require(std::chrono::steady_clock::now() < deadline,"Timed out finishing video");
                continue;
            }
            if (index == AMEDIACODEC_INFO_OUTPUT_BUFFERS_CHANGED) continue;
            if (index == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED) {
                decltype(format) output(AMediaCodec_getOutputFormat(codec.get()),AMediaFormat_delete);
                require(output && track < 0,"Unexpected encoder format change");
                track = AMediaMuxer_addTrack(muxer.get(),output.get());
                require(track >= 0 && AMediaMuxer_start(muxer.get()) == AMEDIA_OK,"Cannot start MP4 track");
                continue;
            }
            require(index >= 0,"H.264 encoding failed");
            if (info.size && !(info.flags & AMEDIACODEC_BUFFER_FLAG_CODEC_CONFIG)) {
                size_t capacity;
                auto bytes = AMediaCodec_getOutputBuffer(codec.get(),index,&capacity);
                info.offset = 0; // NDK returns a pointer to the start of the sample.
                require(bytes && track >= 0 && AMediaMuxer_writeSampleData(muxer.get(),track,bytes,&info) == AMEDIA_OK,
                        "Cannot write MP4 frame");
            }
            require(AMediaCodec_releaseOutputBuffer(codec.get(),index,false) == AMEDIA_OK,"Cannot release video frame");
            if (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) return;
            deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        }
    };
    Renderer renderer(std::move(scene));
    const auto& movie = renderer.scene;
    loadAssignments(renderer,assignmentsPath(path,movie.language),true);
    renderer.msaa.select(movie.settings.msaaSamples);
    if (!movie.settings.postprocessShader.empty()) renderer.setPostprocess(movie.settings.postprocessShader);
    for (int at = movie.renderRange.first; at <= movie.renderRange.last; ++at) {
        drain(false);
        renderer.drawMovieFrame(at);
        auto ns = std::llround((at-movie.renderRange.first)*1e9/movie.fps);
        require(target.timestamp(display,target.surface,ns) && eglSwapBuffers(display,target.surface),"Cannot submit movie frame");
    }
    require(AMediaCodec_signalEndOfInputStream(codec.get()) == AMEDIA_OK,"Cannot finish H.264 stream");
    drain(true);
    require(track >= 0 && AMediaMuxer_stop(muxer.get()) == AMEDIA_OK,"Cannot finish MP4 container");
    writeAndroidDocument(destination,staged.path);
}
}

bool VideoExport::running() const { return job.valid(); }

void VideoExport::start(const fs::path& scene, const fs::path& output) {
    if (running()) throw std::runtime_error("An animation export is already running");
    job = std::async(std::launch::async,encodeMovie,eglGetCurrentDisplay(),scene,output);
}

std::optional<std::string> VideoExport::poll() {
    if (!job.valid() || job.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return {};
    try { job.get(); return "Animation exported"; }
    catch (const std::exception& e) { return e.what(); }
}
