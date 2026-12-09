#pragma once
#include "app_control.hpp"
#include <SDL3/SDL.h>
#include <jni.h>

// The token belongs to this open document. SDL validates it again when draining
// the mailbox, including requests already in flight when the user disconnects.
class AndroidPairing {
public:
    std::string token;
    AndroidPairing() : env(static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv())),
                       activity(static_cast<jobject>(SDL_GetAndroidActivity())),
                       type(env->GetObjectClass(activity)) {}
    ~AndroidPairing() {
        disconnect();
        env->DeleteLocalRef(type);
        env->DeleteLocalRef(activity);
    }
    bool available() const {
        return env->CallBooleanMethod(activity,env->GetMethodID(type,"hasPairingRelay","()Z"));
    }
    void disconnect() {
        if (token.empty()) return;
        token.clear();
        env->CallVoidMethod(activity,env->GetMethodID(type,"stopPairing","()V"));
    }
    std::string connect(const fs::path& mailbox) {
        if (mailbox.empty()) throw std::runtime_error("Live controls unavailable");
        token = newWindowId();
        auto code = newWindowId().substr(0,12);
        auto dir = env->NewStringUTF(mailbox.c_str());
        auto key = env->NewStringUTF(token.c_str());
        auto pin = env->NewStringUTF(code.c_str());
        env->CallVoidMethod(activity,env->GetMethodID(type,"startPairing","(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V"),dir,key,pin);
        env->DeleteLocalRef(dir);
        env->DeleteLocalRef(key);
        env->DeleteLocalRef(pin);
        return code;
    }
private:
    JNIEnv* env;
    jobject activity;
    jclass type;
};
