plugins {
    alias(libs.plugins.android.application)
    alias(libs.plugins.kotlin.compose)
}

// One version for every platform; bin/package checks the same line.
val clippieVersion = providers.fileContents(rootProject.layout.projectDirectory.file("../CMakeLists.txt")).asText.map {
    Regex("""project\(clippie VERSION (\d+\.\d+\.\d+)""").find(it)?.groupValues?.get(1)
        ?: error("No version found in CMakeLists.txt")
}.get()

// Made by `bin/android key`, and never inside the project folder.
val keyFolder: Provider<String> = providers.environmentVariable("CLIPPIE_ANDROID_KEY_DIR")
val savedPassword: String? = keyFolder.orNull?.let {
    providers.fileContents(layout.projectDirectory.file("$it/password")).asText.orNull?.trimEnd('\n')
}

// The license dialog shows the project's own notice and license, so they are not copied by hand.
abstract class LicenseAssets : DefaultTask() {
    @get:InputFiles abstract val licenses: ConfigurableFileCollection
    @get:OutputDirectory abstract val assets: DirectoryProperty

    @TaskAction
    fun copy() = licenses.forEach { it.copyTo(assets.file("licenses/${it.name}").get().asFile, overwrite = true) }
}

val licenseAssets = tasks.register<LicenseAssets>("licenseAssets") {
    licenses.from("../../NOTICE", "../../LICENSE")
}

androidComponents.onVariants { variant ->
    variant.sources.assets?.addGeneratedSourceDirectory(licenseAssets, LicenseAssets::assets)
    // Above the same version from elsewhere, so Google Play offers to take that one over.
    if (variant.buildType == "play")
        variant.outputs.forEach { output -> output.versionCode.set(output.versionCode.get() * 10 + 1) }
}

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
        buildConfigField("boolean", "UPDATES_ITSELF", "true")
    }

    signingConfigs {
        if (savedPassword != null)
            create("own") {
                storeFile = file("${keyFolder.get()}/key.p12")
                storePassword = savedPassword
                keyAlias = "clippie"
                keyPassword = savedPassword
            }
    }

    buildTypes {
        release {
            isMinifyEnabled = true
            isShrinkResources = true
            proguardFiles(getDefaultProguardFile("proguard-android-optimize.txt"))
            // Without an own key, this computer's debug key is good enough to try the app.
            signingConfig = signingConfigs.findByName("own") ?: signingConfigs.getByName("debug")
        }
        // For Google Play, which updates the app itself and forbids an app to do that.
        create("play") {
            initWith(getByName("release"))
            buildConfigField("boolean", "UPDATES_ITSELF", "false")
        }
    }

    buildFeatures.compose = true
    buildFeatures.buildConfig = true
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
