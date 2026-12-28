plugins {
    alias(libs.plugins.android.application)
    alias(libs.plugins.kotlin.compose)
}

// One version for every platform; bin/package checks the same line.
val clippieVersion = providers.fileContents(rootProject.layout.projectDirectory.file("../CMakeLists.txt")).asText.map {
    Regex("""project\(clippie VERSION (\d+\.\d+\.\d+)""").find(it)?.groupValues?.get(1)
        ?: error("No version found in CMakeLists.txt")
}.get()

android {
    namespace = "io.github.thermedwolf.clippie"
    compileSdk = 37
    buildToolsVersion = "36.0.0"

    defaultConfig {
        applicationId = "io.github.thermedwolf.clippie"
        // TLS 1.3, which the connections between devices need, came with Android 10.
        minSdk = 29
        targetSdk = 36
        versionName = clippieVersion
        versionCode = clippieVersion.split(".").fold(0) { code, part -> code * 1000 + part.toInt() }
    }

    buildTypes {
        release {
            isMinifyEnabled = true
            isShrinkResources = true
            proguardFiles(getDefaultProguardFile("proguard-android-optimize.txt"))
            // ponytail: this computer's debug key, until there is a real one to publish with.
            signingConfig = signingConfigs.getByName("debug")
        }
    }

    buildFeatures.compose = true
    androidResources.generateLocaleConfig = true
    lint {
        warningsAsErrors = true
        // Newer versions appear without anything here changing.
        disable += setOf("GradleDependency", "NewerVersionAvailable", "AndroidGradlePluginVersion", "OldTargetApi")
    }
}

dependencies {
    implementation(platform(libs.compose.bom))
    implementation(libs.activity.compose)
    implementation(libs.compose.material3)
    implementation(libs.lifecycle.runtime.compose)

    testImplementation(libs.junit)
    // Android has it built in, but its stand-in for tests on a computer is empty.
    testImplementation(libs.json)
}

tasks.withType<Test>().configureEach {
    // The desktop's own sync code, to test against. bin/android sets it.
    providers.environmentVariable("CLIPPIE_SYNC_PEER").orNull?.let {
        environment("CLIPPIE_SYNC_PEER", it)
        inputs.file(it) // Gradle ignores the variable, and would reuse results from without it or from older code.
    }
}
