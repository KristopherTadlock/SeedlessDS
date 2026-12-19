import java.util.Properties

plugins {
    alias(libs.plugins.android.application)
    alias(libs.plugins.kotlin.compose)
}



val coreDir = (project.findProperty("coreDir") as String?)
    ?: rootProject.file("core").absolutePath

android {
    namespace = "com.seedlessds.app"
    compileSdk = 36
    ndkVersion = "30.0.16248370"

    defaultConfig {
        applicationId = "com.seedlessds.app"
        minSdk = 21
        targetSdk = 36
        versionCode = 115
        versionName = "1.0.4"

        ndk {
            abiFilters += "arm64-v8a"
        }

        externalNativeBuild {
            cmake {
                arguments += "-DSEEDLESS_CORE_DIR=$coreDir"
                System.getenv("SEEDLESS_THIRD_PARTY_DIR")?.let { arguments += "-DSEEDLESS_THIRD_PARTY_DIR=$it" }
                project.findProperty("nativePgo")?.let { arguments += "-DSEEDLESS_USE_PGO=$it" }
                cppFlags += "-std=c++17"
            }
        }
    }

    externalNativeBuild {
        cmake {
            path = file("src/main/cpp/CMakeLists.txt")
            version = "3.22.1"
        }
    }



    val qaSigning = providers.gradleProperty("qaSigning").orNull == "true"
    signingConfigs {
        val local = Properties()
        val localFile = rootProject.file("local.properties")
        if (localFile.isFile) localFile.inputStream().use { local.load(it) }

        create("playUpload") {
            fun uploadProperty(localKey: String, environmentKey: String): String? =
                local.getProperty(localKey)?.takeIf(String::isNotBlank)
                    ?: providers.environmentVariable(environmentKey).orNull

            uploadProperty("PLAY_UPLOAD_KEYSTORE", "SEEDLESS_PLAY_UPLOAD_STORE")?.let { storeFile = file(it) }
            storePassword = uploadProperty("PLAY_UPLOAD_STORE_PASSWORD", "SEEDLESS_PLAY_UPLOAD_STORE_PASSWORD")
            keyAlias = uploadProperty("PLAY_UPLOAD_KEY_ALIAS", "SEEDLESS_PLAY_UPLOAD_ALIAS")
            keyPassword = uploadProperty("PLAY_UPLOAD_KEY_PASSWORD", "SEEDLESS_PLAY_UPLOAD_KEY_PASSWORD")
        }
        create("release") {
            local.getProperty("MELONDS_KEYSTORE")?.let { storeFile = file(it) }
            storePassword = local.getProperty("MELONDS_KEYSTORE_PASSWORD") ?: ""
            keyAlias = local.getProperty("MELONDS_KEY_ALIAS") ?: ""
            keyPassword = local.getProperty("MELONDS_KEY_PASSWORD") ?: ""
        }
        create("shared") {



            storeFile = rootProject.file("keystore/debug.keystore")
            storePassword = "android"
            keyAlias = "androiddebugkey"
            keyPassword = "android"
        }
    }

    buildTypes {
        release {
            isMinifyEnabled = true
            buildConfigField("boolean", "FRAME_CONTROLS", (project.findProperty("frameControls") == "true").toString())

            proguardFiles(getDefaultProguardFile("proguard-android-optimize.txt"), "proguard-rules.pro")
            signingConfig = signingConfigs.getByName(if (qaSigning) "shared" else "release")
        }
        create("playStore") {
            initWith(getByName("release"))
            applicationIdSuffix = ".playstore"
            signingConfig = signingConfigs.getByName(if (qaSigning) "shared" else "playUpload")
            matchingFallbacks += "release"
        }
        debug {
            isMinifyEnabled = false
            buildConfigField("boolean", "FRAME_CONTROLS", "true")
            signingConfig = signingConfigs.getByName("shared")
            applicationIdSuffix = ".debug"
        }
    }

    buildFeatures {
        viewBinding = true
        compose = true
        buildConfig = true
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }

    packaging {
        jniLibs { useLegacyPackaging = false }
    }
}

androidComponents {
    beforeVariants(selector().withBuildType("playStore")) {
        it.minSdk = 24
    }
}

dependencies {
    implementation(libs.androidx.core.ktx)
    implementation(libs.androidx.appcompat)
    implementation(libs.androidx.window)
    implementation(libs.androidx.documentfile)
    implementation(libs.androidx.annotation)
    implementation(libs.material)

    val composeBom = platform(libs.compose.bom)
    implementation(composeBom)
    implementation(libs.compose.ui)
    implementation(libs.compose.ui.graphics)
    implementation(libs.compose.ui.tooling.preview)
    implementation(libs.gson)
    implementation(libs.compose.material)
    implementation(libs.compose.material3)
    implementation(libs.compose.material.icons.extended)
    implementation(libs.androidx.activity.compose)
    implementation(libs.androidx.lifecycle.runtime.ktx)
    implementation(libs.androidx.lifecycle.runtime.compose)
    implementation(libs.androidx.lifecycle.viewmodel.compose)
    debugImplementation(libs.compose.ui.tooling)

    implementation(libs.androidx.datastore.preferences)

    implementation(libs.okhttp)
    implementation(libs.coil.compose)
    implementation(libs.androidx.security.crypto)
}
