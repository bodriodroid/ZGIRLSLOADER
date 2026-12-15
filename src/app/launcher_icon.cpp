#include "launcher_icon.h"

#ifdef __ANDROID__
#include <SDL.h>
#include <jni.h>

#include <string>
#endif

namespace zengine {
namespace launcher {

#ifdef __ANDROID__
namespace {
constexpr int kEnabled = 1, kDisabled = 2, kDontKillApp = 1;   // PackageManager.COMPONENT_ENABLED_STATE_ENABLED / _DISABLED, DONT_KILL_APP

bool setAlias(JNIEnv* env, jobject pm, jstring pkg, const char* cls, bool on) {
    jclass cn = env->FindClass("android/content/ComponentName");
    jmethodID ctor = cn ? env->GetMethodID(cn, "<init>", "(Ljava/lang/String;Ljava/lang/String;)V") : nullptr;
    jstring name = env->NewStringUTF(cls);
    jobject comp = ctor && name ? env->NewObject(cn, ctor, pkg, name) : nullptr;
    jclass pmc = env->GetObjectClass(pm);
    jmethodID set = env->GetMethodID(pmc, "setComponentEnabledSetting", "(Landroid/content/ComponentName;II)V");
    bool ok = false;
    if (comp && set) {
        env->CallVoidMethod(pm, set, comp, on ? kEnabled : kDisabled, kDontKillApp);
        ok = !env->ExceptionCheck();
    }
    if (env->ExceptionCheck()) env->ExceptionClear();
    env->DeleteLocalRef(pmc);
    if (comp) env->DeleteLocalRef(comp);
    if (name) env->DeleteLocalRef(name);
    if (cn) env->DeleteLocalRef(cn);
    return ok;
}
}  // namespace
#endif

bool setOriginalIcon(bool original) {
#ifdef __ANDROID__
    JNIEnv* env = static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
    jobject act = static_cast<jobject>(SDL_AndroidGetActivity());
    if (!env || !act) return false;
    bool ok = false;
    jclass actCls = env->GetObjectClass(act);
    jmethodID getPm = env->GetMethodID(actCls, "getPackageManager", "()Landroid/content/pm/PackageManager;");
    jmethodID getPkg = env->GetMethodID(actCls, "getPackageName", "()Ljava/lang/String;");
    jobject pm = getPm ? env->CallObjectMethod(act, getPm) : nullptr;
    jstring pkg = getPkg ? static_cast<jstring>(env->CallObjectMethod(act, getPkg)) : nullptr;
    if (pm && pkg) {
        // the one that is going to show is enabled first, so the app never has no launcher entry
        const char* want = original ? "org.bodriodroid.zgirlsmobile.LauncherOriginal" : "org.bodriodroid.zgirlsmobile.LauncherAltered";
        const char* drop = original ? "org.bodriodroid.zgirlsmobile.LauncherAltered" : "org.bodriodroid.zgirlsmobile.LauncherOriginal";
        ok = setAlias(env, pm, pkg, want, true) && setAlias(env, pm, pkg, drop, false);
    }
    if (env->ExceptionCheck()) env->ExceptionClear();
    if (pkg) env->DeleteLocalRef(pkg);
    if (pm) env->DeleteLocalRef(pm);
    env->DeleteLocalRef(actCls);
    env->DeleteLocalRef(act);
    SDL_Log("launcher icon: %s %s", original ? "Original (heart)" : "Altered", ok ? "set" : "NOT switched");
    return ok;
#else
    (void)original;
    return false;
#endif
}

}  // namespace launcher
}  // namespace zengine
