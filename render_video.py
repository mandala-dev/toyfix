"""Encode a ToyFix scene to an H.264 MP4 using FFmpeg."""
import argparse
import os
import pathlib
import subprocess
import tempfile


def encode(renderer, scene, output, ffmpeg):
    creation_flags = subprocess.CREATE_NO_WINDOW if os.name == "nt" else 0
    command = [os.fspath(renderer.resolve()), os.fspath(scene)]
    width, height, fps, _ = subprocess.check_output(command + ["--info"], text=True, creationflags=creation_flags).split()
    output = output.resolve()
    descriptor, temporary = tempfile.mkstemp(prefix=".toyfix-", suffix=".mp4", dir=output.parent)
    os.close(descriptor)
    encoded = pathlib.Path(temporary)
    try:
        with subprocess.Popen(command + ["--raw"], stdout=subprocess.PIPE, creationflags=creation_flags) as frames:
            try:
                subprocess.run([
                    ffmpeg, "-hide_banner", "-loglevel", "error", "-nostdin", "-y",
                    "-f", "rawvideo", "-pixel_format", "rgb24",
                    "-video_size", f"{width}x{height}", "-framerate", fps,
                    "-i", "pipe:0", "-vf", "vflip,pad=ceil(iw/2)*2:ceil(ih/2)*2",
                    "-c:v", "libx264", "-profile:v", "baseline",
                    "-pix_fmt", "yuv420p", "-movflags", "+faststart", os.fspath(encoded),
                ], stdin=frames.stdout, check=True, creationflags=creation_flags)
            finally:
                frames.stdout.close()
            if frames.wait():
                raise RuntimeError("ToyFix rendering failed")
        encoded.replace(output)
    finally:
        encoded.unlink(missing_ok=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("renderer", type=pathlib.Path)
    parser.add_argument("scene", type=pathlib.Path)
    parser.add_argument("output", type=pathlib.Path)
    parser.add_argument("--ffmpeg", default="ffmpeg")
    args = parser.parse_args()
    try:
        encode(args.renderer, args.scene, args.output, args.ffmpeg)
    except (OSError, ValueError, RuntimeError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"ToyFix video: {error}\n")
