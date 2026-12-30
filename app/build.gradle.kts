import java.util.Properties
import javax.inject.Inject
import org.gradle.process.ExecOperations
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
    // r28 links native code for 16 KB pages by default, which Google Play
    // requires for apps that target Android 15 or later.
    ndkVersion = "28.2.13676358"

    defaultConfig {
        applicationId = "io.github.abooodbah.leanbook"
        minSdk = 26
        targetSdk = 36
        versionCode = 3
        versionName = "0.2.0"
        testInstrumentationRunner = "androidx.test.runner.AndroidJUnitRunner"
        ndk {
            // No phone that runs Android 8 or later uses 32-bit x86; emulators
            // and Chromebooks are x86_64.
            abiFilters += listOf("arm64-v8a", "armeabi-v7a", "x86_64")
        }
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

    externalNativeBuild {
        cmake {
            path = file("src/main/cpp/CMakeLists.txt")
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

    // The Language choice can show Chinese, Japanese or Russian on a phone set to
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

/**
 * The desktop's test books, written by its own make_books.py at build time
 * (never committed), with the desktop core's output for them and the
 * queries, for the instrumented tests of the core (CoreOutputTest).
 */
abstract class MakeTestBooks @Inject constructor(private val exec: ExecOperations) : DefaultTask() {
    @get:InputDirectory
    abstract val nativeTests: DirectoryProperty

    @get:OutputDirectory
    abstract val outputDir: DirectoryProperty

    @TaskAction
    fun make() {
        val out = outputDir.get().asFile
        out.deleteRecursively()
        val books = File(out, "books").apply { mkdirs() }
        val tests = nativeTests.get().asFile
        exec.exec { commandLine("python3", File(tests, "desktop/fixtures/make_books.py").path, books.path) }
        // The font make_books.py writes beside the book is not a book.
        books.listFiles()!!.filter { it.extension != "epub" }.forEach { it.delete() }
        File(tests, "desktop-core-output.txt").copyTo(File(out, "core/desktop-core-output.txt"))
        File(tests, "book-dump-queries.txt").copyTo(File(out, "core/book-dump-queries.txt"))
        File(tests, "desktop/fixtures/find-cases.txt").copyTo(File(out, "core/find-cases.txt"))
    }
}

val makeTestBooks = tasks.register<MakeTestBooks>("makeTestBooks") {
    nativeTests.set(rootProject.layout.projectDirectory.dir("native-tests"))
    outputDir.set(layout.buildDirectory.dir("generated/testBooks"))
}

androidComponents {
    onVariants(selector().withBuildType("debug")) { variant ->
        variant.androidTest?.sources?.assets?.addGeneratedSourceDirectory(makeTestBooks, MakeTestBooks::outputDir)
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
