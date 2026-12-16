// ZGirlsSDK: tools for making content for ZGirlsMobile / ZGirlsLoader, written in Kotlin.
//   :core  pure Kotlin (JVM + Android): pictures -> .dds, stage (level) maker, .art / .art-pt extractor, inspector
//   :pc    command line + desktop window (Swing) -> zgirls-sdk.jar (and an .exe/.deb/.dmg with jpackage)
//   :app   the Android app (APK), same core
pluginManagement {
    repositories { gradlePluginPortal(); google(); mavenCentral() }
    plugins {   // default versions: a module only resolves the plugins it applies
        kotlin("jvm") version "2.0.21"
        kotlin("android") version "2.0.21"
        id("com.android.application") version "8.7.3"
    }
}
dependencyResolutionManagement {
    repositories { google(); mavenCentral() }
}
rootProject.name = "ZGirlsSDK"
include(":core", ":pc")
// the Android app needs the Android SDK: it is only part of the build when asked for (-PwithApp or ANDROID_HOME is set)
if (providers.gradleProperty("withApp").isPresent || System.getenv("ANDROID_HOME") != null || System.getenv("ANDROID_SDK_ROOT") != null) {
    include(":app")
}
