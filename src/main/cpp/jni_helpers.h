#pragma once

#include <jni.h>
#include <cstdio>
#include <string>

#define LOG_JNI_ERROR(fmt, ...) printf("[JNI Error] " fmt "\n", ##__VA_ARGS__)

inline bool CheckJNIExceptionAndClear(JNIEnv* env, const char* context) {
    if (env->ExceptionCheck()) {
        env->ExceptionDescribe();
        env->ExceptionClear();
        LOG_JNI_ERROR("JNI Exception in %s", context);
        return true;
    }
    return false;
}

inline bool CheckJNIExceptionOnly(JNIEnv* env) {
    return env->ExceptionCheck();
}

#define JNI_TRY(env, context, action) \
    do { \
        action; \
        if (CheckJNIExceptionAndClear(env, context)) { \
            return; \
        } \
    } while(0)

#define JNI_TRY_RETURN(env, context, action, retVal) \
    do { \
        action; \
        if (CheckJNIExceptionAndClear(env, context)) { \
            return retVal; \
        } \
    } while(0)

#define JNI_CHECK_NULL(env, ptr, context, retVal) \
    do { \
        if ((ptr) == nullptr) { \
            if (CheckJNIExceptionOnly(env)) { \
                env->ExceptionDescribe(); \
                env->ExceptionClear(); \
            } \
            LOG_JNI_ERROR("Null pointer in %s: %s", context, #ptr); \
            return retVal; \
        } \
    } while(0)

#define JNI_CHECK_VALID_HANDLE(env, handle, context, retVal) \
    do { \
        if ((handle) == 0 || (handle) == VK_NULL_HANDLE) { \
            LOG_JNI_ERROR("Invalid handle in %s: %s", context, #handle); \
            return retVal; \
        } \
    } while(0)

#define JNI_NEW_STRING_utf8(env, varname, cstr, context) \
    jstring varname = env->NewStringUTF(cstr); \
    if (varname == nullptr) { \
        if (CheckJNIExceptionOnly(env)) { \
            env->ExceptionDescribe(); \
            env->ExceptionClear(); \
        } \
        LOG_JNI_ERROR("NewStringUTF failed in %s", context); \
        return nullptr; \
    }

#define JNI_GET_ARRAY_ELEMENTS(env, arrType, varname, jarray, isCopy, context, retVal) \
    arrType* varname = env->Get##arrType##ArrayElements(jarray, &isCopy); \
    if (varname == nullptr) { \
        if (CheckJNIExceptionOnly(env)) { \
            env->ExceptionDescribe(); \
            env->ExceptionClear(); \
        } \
        LOG_JNI_ERROR("Get%sArrayElements failed in %s", #arrType, context); \
        return retVal; \
    }

#define JNI_RELEASE_ARRAY_ELEMENTS(env, arrType, jarray, elems, mode) \
    env->Release##arrType##ArrayElements(jarray, elems, mode)

inline jint JNI_GetVersion(JNIEnv* env) {
    jint version = env->GetVersion();
    if (CheckJNIExceptionAndClear(env, "GetVersion")) {
        return 0;
    }
    return version;
}

inline jclass JNI_FindClass(JNIEnv* env, const char* name) {
    jclass cls = env->FindClass(name);
    if (CheckJNIExceptionAndClear(env, name)) {
        return nullptr;
    }
    return cls;
}

inline jmethodID JNI_GetMethodID(JNIEnv* env, jclass cls, const char* name, const char* sig) {
    jmethodID mid = env->GetMethodID(cls, name, sig);
    if (CheckJNIExceptionAndClear(env, name)) {
        return nullptr;
    }
    return mid;
}

inline jmethodID JNI_GetStaticMethodID(JNIEnv* env, jclass cls, const char* name, const char* sig) {
    jmethodID mid = env->GetStaticMethodID(cls, name, sig);
    if (CheckJNIExceptionAndClear(env, name)) {
        return nullptr;
    }
    return mid;
}
