import java.util.Properties
import org.jetbrains.kotlin.gradle.dsl.JvmTarget

plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
}

// The signing key stays on the maintainer's machine. keystore.properties and
// every keystore file are ignored by git. CI writes the file from repository
// secrets: the upload key for the Play bundle, the release key for the GitHub
// release. Without the file, release builds come out unsigned. Pass
// -PdebugSignRelease to sign them with the debug key instead, so they install
// for testing (CI does this for its emulator measurements).
val uploadKey = rootProject.file("keystore.properties").takeIf { it.isFile }?.let { file ->
    Properties().apply { file.inputStream().use { load(it) } }
}
val debugSignRelease = providers.gradleProperty("debugSignRelease").isPresent

android {
    namespace = "io.github.abooodbah.leanbook"
    compileSdk = 36

    defaultConfig {
        applicationId = "io.github.abooodbah.leanbook"
        minSdk = 26
        targetSdk = 36
        versionCode = 1
        versionName = "0.0.0"
        testInstrumentationRunner = "androidx.test.runner.AndroidJUnitRunner"
    }

    signingConfigs {
        if (uploadKey != null) {
            create("upload") {
                storeFile = rootProject.file(uploadKey.getProperty("storeFile"))
                storePassword = uploadKey.getProperty("storePassword")
                keyAlias = uploadKey.getProperty("keyAlias")
                keyPassword = uploadKey.getProperty("keyPassword")
            }
        }
    }

    buildTypes {
        release {
            isMinifyEnabled = true
            isShrinkResources = true
            proguardFiles(
                getDefaultProguardFile("proguard-android-optimize.txt"),
                "proguard-rules.pro",
            )
            signingConfig = signingConfigs.findByName("upload") ?: signingConfigs.getByName("debug").takeIf { debugSignRelease }
        }
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }

    lint {
        abortOnError = true
        checkReleaseBuilds = true
        // Reports go to the CI artifact so a failure can be read without a rerun.
        htmlReport = true
        xmlReport = false
    }

    // The dependency list that AGP encrypts for Google Play is kept out of the
    // APK and kept in the Play bundle.
    dependenciesInfo {
        includeInApk = false
        includeInBundle = true
    }

    // The Language choice can show Chinese or Japanese on a phone set to
    // another language. From a bundle, Google Play installs only the phone's
    // own languages, so the strings stay in the base APK instead of language
    // splits.
    bundle {
        language {
            enableSplit = false
        }
    }

    testOptions {
        unitTests.isReturnDefaultValues = false
    }

    // Only kotlin-reflect reads the compiler's metadata, and the app does not
    // use it.
    packaging {
        resources {
            excludes += listOf("kotlin/**", "kotlin-tooling-metadata.json", "META-INF/*.kotlin_module")
        }
    }
}

kotlin {
    compilerOptions {
        jvmTarget.set(JvmTarget.JVM_17)
    }
}

dependencies {
    testImplementation("junit:junit:4.13.2")
    // org.json is part of Android, but only as stubs in JVM tests.
    testImplementation("org.json:json:20240303")

    androidTestImplementation("androidx.test:core:1.7.0")
    androidTestImplementation("androidx.test:runner:1.7.0")
    androidTestImplementation("androidx.test:rules:1.7.0")
    androidTestImplementation("androidx.test.ext:junit:1.3.0")
}
