plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
}

android {
    namespace = "io.machsdir.scanner"
    compileSdk = 34

    defaultConfig {
        applicationId = "io.machsdir.scanner"
        minSdk = 26
        targetSdk = 34
        versionCode = 41100
        versionName = "4.11.0"
    }

    // Release-Signatur aus Umgebungsvariablen (GitHub-Secrets), sonst Debug-Signatur
    signingConfigs {
        create("release") {
            val ks = System.getenv("MACHSDIR_KEYSTORE")
            if (ks != null && file(ks).exists()) {
                storeFile = file(ks)
                storePassword = System.getenv("MACHSDIR_KEYSTORE_PASSWORD")
                keyAlias = System.getenv("MACHSDIR_KEY_ALIAS")
                keyPassword = System.getenv("MACHSDIR_KEY_PASSWORD")
            }
        }
    }

    buildTypes {
        release {
            isMinifyEnabled = false
            val rel = signingConfigs.getByName("release")
            signingConfig = if (rel.storeFile != null) rel else signingConfigs.getByName("debug")
        }
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
    kotlinOptions {
        jvmTarget = "17"
    }
    lint {
        abortOnError = false
        checkReleaseBuilds = false
    }
}
