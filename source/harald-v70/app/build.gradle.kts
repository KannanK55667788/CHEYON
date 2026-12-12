import java.util.Properties

plugins {
    alias(libs.plugins.android.application)
    alias(libs.plugins.kotlin.android)
    alias(libs.plugins.kotlin.compose)
    alias(libs.plugins.paparazzi)
}

val secrets = Properties().apply {
    listOf("secrets.defaults.properties", "secrets.properties")
        .map { rootProject.file(it) }
        .filter { it.exists() }
        .forEach { file -> file.inputStream().use { load(it) } }
}
val mapsApiKey: String = secrets.getProperty("MAPS_API_KEY", "")

android {
    namespace = "com.visteon.connect"
    compileSdk = 35

    defaultConfig {
        applicationId = "com.visteon.connect"
        minSdk = 26
        targetSdk = 35
        versionCode = 19
        versionName = "1.7.0-harald-v70"

        testInstrumentationRunner = "androidx.test.runner.AndroidJUnitRunner"
        vectorDrawables { useSupportLibrary = true }

        manifestPlaceholders["MAPS_API_KEY"] = mapsApiKey
        buildConfigField("Boolean", "HAS_MAPS_API_KEY", mapsApiKey.isNotBlank().toString())
        buildConfigField("int", "NAV_PROTOCOL_VERSION", "1")
        fun quoted(value: String): String = "\"" + value.replace("\\", "\\\\").replace("\"", "\\\"") + "\""
        buildConfigField("String", "AUDIUS_API_KEY", quoted(secrets.getProperty("AUDIUS_API_KEY", "")))
        buildConfigField("String", "VALHALLA_URL", quoted(secrets.getProperty("VALHALLA_URL", "https://valhalla1.openstreetmap.de/route")))
        buildConfigField("String", "PHOTON_URL", quoted(secrets.getProperty("PHOTON_URL", "https://photon.komoot.io/api/")))
    }

    buildTypes {
        release {
            isMinifyEnabled = true
            proguardFiles(getDefaultProguardFile("proguard-android-optimize.txt"), "proguard-rules.pro")
        }
    }
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
    kotlinOptions {
        jvmTarget = "17"
    }
    buildFeatures {
        compose = true
        buildConfig = true
    }
    packaging {
        resources { excludes += "/META-INF/{AL2.0,LGPL2.1}" }
    }
    testOptions {
        unitTests.isReturnDefaultValues = true
    }
}

dependencies {
    implementation("org.maplibre.gl:android-sdk:11.8.0")
    implementation(libs.androidx.core.ktx)
    implementation(libs.androidx.core.splashscreen)
    implementation(libs.androidx.lifecycle.runtime.ktx)
    implementation(libs.androidx.lifecycle.runtime.compose)
    implementation(libs.androidx.lifecycle.viewmodel.compose)
    implementation(libs.androidx.lifecycle.service)
    implementation(libs.androidx.activity.compose)
    implementation(platform(libs.androidx.compose.bom))
    implementation(libs.androidx.compose.ui)
    implementation(libs.androidx.compose.ui.graphics)
    implementation(libs.androidx.compose.ui.tooling.preview)
    implementation(libs.androidx.compose.material3)
    implementation(libs.androidx.compose.material.icons.extended)
    implementation(libs.androidx.navigation.compose)
    implementation(libs.androidx.datastore.preferences)
    implementation(libs.androidx.media3.exoplayer)
    implementation(libs.androidx.media3.session)
    implementation(libs.kotlinx.coroutines.android)

    testImplementation(libs.junit)
    testImplementation(libs.kotlinx.coroutines.test)

    androidTestImplementation(libs.androidx.junit)
    androidTestImplementation(libs.androidx.espresso.core)
    androidTestImplementation(platform(libs.androidx.compose.bom))
    androidTestImplementation(libs.androidx.compose.ui.test.junit4)
    debugImplementation(libs.androidx.compose.ui.tooling)
    debugImplementation(libs.androidx.compose.ui.test.manifest)
}
