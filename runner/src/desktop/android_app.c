/* JNI entry points of the shared game screen (android/java, SnesGameActivity.java). */
#include <jni.h>
#include "android_host.h"

#define JFN(name) Java_io_snesrecomp_app_SnesGameActivity_##name

JNIEXPORT void JNICALL JFN(nativeInput)(JNIEnv *env, jclass cls, jint buttons) {
  (void)env; (void)cls;
  snesrecomp_android_input((uint32_t)buttons);
}
JNIEXPORT void JNICALL JFN(nativePauseGame)(JNIEnv *env, jclass cls, jboolean paused) {
  (void)env; (void)cls;
  snesrecomp_android_pause(paused ? 1 : 0);
}
JNIEXPORT void JNICALL JFN(nativeQuitGame)(JNIEnv *env, jclass cls) {
  (void)env; (void)cls;
  snesrecomp_android_quit();
}
