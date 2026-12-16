plugins {
    kotlin("jvm")
    application
}

kotlin { jvmToolchain(17) }

dependencies {
    implementation(project(":core"))
    testImplementation(kotlin("test"))
}

sourceSets {
    // the CLI tests use the synthetic character of :core's tests
    test { resources.srcDir("../core/src/test/resources") }
}

application {
    mainClass.set("org.bodriodroid.zgirlssdk.pc.MainKt")
    applicationName = "zgirls-sdk"
}

tasks.test {
    useJUnitPlatform()
    testLogging { events("passed", "failed", "skipped"); exceptionFormat = org.gradle.api.tasks.testing.logging.TestExceptionFormat.FULL }
}

// zgirls-sdk.jar: everything in one file, `java -jar zgirls-sdk.jar` (window) or `java -jar zgirls-sdk.jar dds picture.png`
tasks.jar {
    archiveFileName.set("zgirls-sdk.jar")
    manifest { attributes["Main-Class"] = "org.bodriodroid.zgirlssdk.pc.MainKt" }
    duplicatesStrategy = DuplicatesStrategy.EXCLUDE
    from({ configurations.runtimeClasspath.get().map { if (it.isDirectory) it else zipTree(it) } })
    exclude("META-INF/*.SF", "META-INF/*.DSA", "META-INF/*.RSA")
}
