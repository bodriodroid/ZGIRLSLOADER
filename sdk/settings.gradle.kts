// ZGirlsSDK: tools for making content for ZGirlsMobile / ZGirlsLoader, written in Kotlin.
//   :core  pure Kotlin (JVM + Android): pictures -> .dds, stage (level) maker, .art / .art-pt extractor, inspector
//   :pc    command line + desktop window (Swing) -> zgirls-sdk.jar (and an .exe/.deb/.dmg with jpackage)
//   :app   the Android app (APK), same core
pluginManagement {
    repositories { gradlePluginPortal(); google(); mavenCentral(); maven("https://maven-central.storage-download.googleapis.com/maven2/") }
    plugins {   // default versions: a module only resolves the plugins it applies
        kotlin("jvm") version "2.0.21"
        kotlin("android") version "2.0.21"
        id("com.android.application") version "8.7.3"
    }
}
dependencyResolutionManagement {
    // Maven Central answers 429 to busy CI runners now and then: Google's mirror of it is the second source
    repositories { google(); mavenCentral(); maven("https://maven-central.storage-download.googleapis.com/maven2/") }
}
rootProject.name = "ZGirlsSDK"
include(":core", ":pc")
// the Android app needs the Android SDK and the Android Gradle plugin: it is only part of the build when asked for with -PwithApp
// (not by ANDROID_HOME: the GitHub runners have it set, and the PC jar must not depend on the Android toolchain)
if (providers.gradleProperty("withApp").isPresent) {
    include(":app")
}
