#include <jni.h>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "sofia/crypto.hpp"
#include "sofia/engine.hpp"

namespace {

std::string jstring_to_std(JNIEnv* env, jstring jstr) {
    if (!jstr) return {};
    const char* chars = env->GetStringUTFChars(jstr, nullptr);
    if (!chars) return {};
    std::string out(chars);
    env->ReleaseStringUTFChars(jstr, chars);
    return out;
}

sofia::SofiaEngine* from_handle(jlong handle) {
    return reinterpret_cast<sofia::SofiaEngine*>(handle);
}

jobjectArray entries_to_java_array(JNIEnv* env, const std::vector<sofia::VaultEntry>& entries) {
    jclass cls = env->FindClass("com/sofia/assistant/core/NativeVaultEntry");
    if (!cls) return nullptr;
    jmethodID ctor = env->GetMethodID(
        cls,
        "<init>",
        "(JLjava/lang/String;JJLjava/lang/String;Ljava/lang/String;)V");
    if (!ctor) return nullptr;

    jobjectArray arr = env->NewObjectArray(static_cast<jsize>(entries.size()), cls, nullptr);
    for (size_t i = 0; i < entries.size(); ++i) {
        const auto& e = entries[i];
        jstring jcat = env->NewStringUTF(sofia::category_to_string(e.category).c_str());
        jstring jtitle = env->NewStringUTF(e.title.c_str());
        jstring jcontent = env->NewStringUTF(e.content.c_str());
        jobject obj = env->NewObject(
            cls,
            ctor,
            static_cast<jlong>(e.id),
            jcat,
            static_cast<jlong>(e.created_epoch_ms),
            static_cast<jlong>(e.updated_epoch_ms),
            jtitle,
            jcontent);
        env->SetObjectArrayElement(arr, static_cast<jsize>(i), obj);
        env->DeleteLocalRef(jcat);
        env->DeleteLocalRef(jtitle);
        env->DeleteLocalRef(jcontent);
        env->DeleteLocalRef(obj);
    }
    return arr;
}

}  // namespace

extern "C" {

JNIEXPORT jlong JNICALL
Java_com_sofia_assistant_core_SofiaBridge_nativeCreate(JNIEnv*, jobject) {
    auto* engine = new sofia::SofiaEngine();
    return reinterpret_cast<jlong>(engine);
}

JNIEXPORT void JNICALL
Java_com_sofia_assistant_core_SofiaBridge_nativeDestroy(JNIEnv*, jobject, jlong handle) {
    auto* engine = from_handle(handle);
    delete engine;
}

JNIEXPORT jboolean JNICALL
Java_com_sofia_assistant_core_SofiaBridge_nativeUnlockVault(
    JNIEnv* env, jobject, jlong handle, jstring jpath, jbyteArray jdek) {
    auto* engine = from_handle(handle);
    if (!engine || !jpath || !jdek) return JNI_FALSE;

    const jsize len = env->GetArrayLength(jdek);
    if (len != static_cast<jsize>(sofia::crypto::kKeySize)) return JNI_FALSE;

    jbyte* raw = env->GetByteArrayElements(jdek, nullptr);
    if (!raw) return JNI_FALSE;

    std::string path = jstring_to_std(env, jpath);
    const bool ok = engine->unlock_vault(
        path,
        std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(raw), static_cast<size_t>(len)));

    // Wipe temporary JNI copy before releasing
    sofia::crypto::secure_zero(raw, static_cast<size_t>(len));
    env->ReleaseByteArrayElements(jdek, raw, JNI_ABORT);
    return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_sofia_assistant_core_SofiaBridge_nativeLockVault(JNIEnv*, jobject, jlong handle) {
    if (auto* engine = from_handle(handle)) {
        engine->lock_vault();
    }
}

JNIEXPORT jboolean JNICALL
Java_com_sofia_assistant_core_SofiaBridge_nativeIsUnlocked(JNIEnv*, jobject, jlong handle) {
    auto* engine = from_handle(handle);
    return (engine && engine->is_unlocked()) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_sofia_assistant_core_SofiaBridge_nativeUpdateDeviceState(
    JNIEnv* env,
    jobject,
    jlong handle,
    jstring jmodel,
    jstring jposture,
    jfloat hinge_angle,
    jboolean bt_connected,
    jstring jbt_name,
    jint battery_pct,
    jboolean charging,
    jfloat imu_rms,
    jfloat gps_speed,
    jstring jmotion_ctx) {
    auto* engine = from_handle(handle);
    if (!engine) return;

    sofia::DeviceState st;
    st.device_model = jstring_to_std(env, jmodel);
    st.fold_posture = jstring_to_std(env, jposture);
    st.hinge_angle_deg = hinge_angle;
    st.bt_headphones_connected = (bt_connected == JNI_TRUE);
    st.bt_device_name = jstring_to_std(env, jbt_name);
    st.battery_pct = battery_pct;
    st.charging = (charging == JNI_TRUE);
    st.imu_vibration_rms = imu_rms;
    st.gps_speed_kmh = gps_speed;
    st.motion_context = jstring_to_std(env, jmotion_ctx);
    engine->update_device_state(st);
}

JNIEXPORT void JNICALL
Java_com_sofia_assistant_core_SofiaBridge_nativeSetFirewallMode(
    JNIEnv*, jobject, jlong handle, jint mode) {
    if (auto* engine = from_handle(handle)) {
        engine->set_firewall_mode(sofia::firewall_mode_from_int(mode));
    }
}

JNIEXPORT jobject JNICALL
Java_com_sofia_assistant_core_SofiaBridge_nativeProcessInput(
    JNIEnv* env, jobject, jlong handle, jstring jinput, jlong now_ms) {
    auto* engine = from_handle(handle);
    if (!engine) return nullptr;

    auto resp = engine->process_input(jstring_to_std(env, jinput), static_cast<uint64_t>(now_ms));

    jclass cls = env->FindClass("com/sofia/assistant/core/NativeReply");
    if (!cls) return nullptr;
    jmethodID ctor = env->GetMethodID(cls, "<init>", "(Ljava/lang/String;Ljava/lang/String;ZJ)V");
    if (!ctor) return nullptr;

    jstring jtext = env->NewStringUTF(resp.text.c_str());
    jstring jsrc = env->NewStringUTF(sofia::response_source_to_string(resp.source).c_str());
    jobject obj = env->NewObject(
        cls,
        ctor,
        jtext,
        jsrc,
        resp.should_lock_vault ? JNI_TRUE : JNI_FALSE,
        static_cast<jlong>(resp.latency_us));
    env->DeleteLocalRef(jtext);
    env->DeleteLocalRef(jsrc);
    return obj;
}

JNIEXPORT jlong JNICALL
Java_com_sofia_assistant_core_SofiaBridge_nativeAddVaultEntry(
    JNIEnv* env, jobject, jlong handle, jstring jcat, jstring jtitle, jstring jcontent, jlong now_ms) {
    auto* engine = from_handle(handle);
    if (!engine) return 0;
    auto cat = sofia::category_from_string(jstring_to_std(env, jcat));
    return static_cast<jlong>(engine->add_vault_entry(
        cat,
        jstring_to_std(env, jtitle),
        jstring_to_std(env, jcontent),
        static_cast<uint64_t>(now_ms)));
}

JNIEXPORT jboolean JNICALL
Java_com_sofia_assistant_core_SofiaBridge_nativeDeleteVaultEntry(
    JNIEnv*, jobject, jlong handle, jlong id) {
    auto* engine = from_handle(handle);
    if (!engine) return JNI_FALSE;
    return engine->delete_vault_entry(static_cast<uint64_t>(id)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jobjectArray JNICALL
Java_com_sofia_assistant_core_SofiaBridge_nativeListVaultEntries(
    JNIEnv* env, jobject, jlong handle) {
    auto* engine = from_handle(handle);
    if (!engine) return nullptr;
    return entries_to_java_array(env, engine->list_vault_entries());
}

JNIEXPORT jobjectArray JNICALL
Java_com_sofia_assistant_core_SofiaBridge_nativeSearchVault(
    JNIEnv* env, jobject, jlong handle, jstring jquery) {
    auto* engine = from_handle(handle);
    if (!engine) return nullptr;
    return entries_to_java_array(env, engine->search_vault(jstring_to_std(env, jquery)));
}

}  // extern "C"

