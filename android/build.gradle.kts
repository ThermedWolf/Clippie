buildscript {
    dependencies {
        // The Android plugin brings an older Kotlin; it must match the Compose compiler.
        classpath(libs.kotlin.gradle.plugin)
    }
}

plugins {
    alias(libs.plugins.android.application) apply false
    alias(libs.plugins.kotlin.compose) apply false
}

// Outside the project folder: Syncthing shares that between machines.
val buildFolder = providers.environmentVariable("CLIPPIE_ANDROID_BUILD_DIR")
    .orElse(providers.systemProperty("user.home").map { "$it/.cache/clippie-android-build" })

allprojects {
    layout.buildDirectory = file("${buildFolder.get()}/${project.name}")
}
