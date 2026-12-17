import java.util.Properties
plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
    id("org.jetbrains.kotlin.plugin.compose")
}

android {
    namespace = "com.lagunacockpit.autoradio"
    compileSdk = 34

    defaultConfig {
        applicationId = "com.lagunacockpit.autoradio"
        minSdk = 26
        targetSdk = 30          // 30 : lecture des réglages internes de l autoradio (volume) encore permise
        versionCode = 17
        ndk { abiFilters += listOf("arm64-v8a", "armeabi-v7a", "x86_64") }
        versionName = "0.17"
        // Home Assistant : adresse et jeton dans ha.properties (privé, hors dépôt)
        val ha = Properties().apply {
            val f = rootProject.file("ha.properties")
            if (f.exists()) f.inputStream().use { load(it) }
        }
        buildConfigField("String", "HA_URL", "\"" + ha.getProperty("url", "") + "\"")
        buildConfigField("String", "HA_TOKEN", "\"" + ha.getProperty("token", "") + "\"")
    }
    buildTypes {
        release {
            isMinifyEnabled = true
            isShrinkResources = true
            proguardFiles(getDefaultProguardFile("proguard-android-optimize.txt"), "proguard-rules.pro")
            signingConfig = signingConfigs.getByName("debug")
        }
    }
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
    kotlinOptions { jvmTarget = "17" }
    externalNativeBuild { cmake { path = file("src/main/cpp/CMakeLists.txt"); version = "3.22.1" } }
    ndkVersion = "27.2.12479018"
    lint { disable += "ExpiredTargetSdkVersion" }   // installée à la main, pas sur le Play Store
    buildFeatures {
        compose = true
        buildConfig = true
    }
}

dependencies {
    val bom = platform("androidx.compose:compose-bom:2024.12.01")
    implementation(bom)
    implementation("androidx.compose.ui:ui")
    implementation("androidx.compose.foundation:foundation")
    implementation("androidx.compose.material3:material3")
    implementation("androidx.activity:activity-compose:1.9.3")
    implementation("androidx.lifecycle:lifecycle-runtime-compose:2.8.7")
    implementation("androidx.core:core-ktx:1.13.1")
    implementation("org.jetbrains.kotlinx:kotlinx-coroutines-android:1.9.0")
    implementation("com.github.mik3y:usb-serial-for-android:3.8.1")
    implementation("androidx.compose.material:material-icons-extended")
}
