#pragma once
// Android: os sons de fábrica vão dentro do APK (assets/sons.zip) e são extraídos uma vez para a pasta do app.
#include <juce_core/juce_core.h>
#include "AppDefaults.h"

#if JUCE_ANDROID
 #include <android/asset_manager.h>
 #include <android/asset_manager_jni.h>

inline bool extractAndroidSounds(const juce::File& dest) {
    const auto flag = dest.getChildFile(".versao");
    if (flag.loadFileAsString() == JUCE_APPLICATION_VERSION_STRING && dest.isDirectory()) return true;
    auto* env = juce::getEnv();
    auto ctx = juce::getAppContext();
    if (env == nullptr || ctx.get() == nullptr) return false;
    jclass cls = env->GetObjectClass(ctx.get());
    jmethodID getAssets = env->GetMethodID(cls, "getAssets", "()Landroid/content/res/AssetManager;");
    jobject am = env->CallObjectMethod(ctx.get(), getAssets);
    AAssetManager* mgr = am != nullptr ? AAssetManager_fromJava(env, am) : nullptr;
    if (mgr == nullptr) return false;
    AAsset* a = AAssetManager_open(mgr, "sons.zip", AASSET_MODE_STREAMING);
    if (a == nullptr) return false;
    const auto zipFile = dest.getSiblingFile("sons-tmp.zip");
    zipFile.deleteFile();
    {
        juce::FileOutputStream out(zipFile);
        char buf[1 << 16];
        int n;
        while ((n = AAsset_read(a, buf, sizeof(buf))) > 0) out.write(buf, static_cast<size_t>(n));
    }
    AAsset_close(a);
    dest.deleteRecursively();
    dest.createDirectory();
    juce::ZipFile z(zipFile);
    const auto r = z.uncompressTo(dest, true);
    zipFile.deleteFile();
    if (r.failed()) return false;
    flag.replaceWithText(JUCE_APPLICATION_VERSION_STRING);
    return true;
}
#endif
