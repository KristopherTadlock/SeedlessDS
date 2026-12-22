/* The app's side of ra_core.c: JNI for RaNative.kt. */
#include <jni.h>
#include <stdlib.h>
#include <stdint.h>
#include <android/log.h>
#include "ra_core.h"

#define TAG "RAClient"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, TAG, __VA_ARGS__)

extern uint32_t ra_read_memory(uint32_t addr, uint8_t *buf, uint32_t n);

static JavaVM *g_vm = NULL;
static jclass g_cls = NULL;
static jmethodID mid_serverCall = NULL, mid_onLogin = NULL, mid_onLoad = NULL, mid_onEvent = NULL;
static jmethodID mid_onLbEvent = NULL, mid_onLbEntries = NULL;

JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM *vm, void *reserved) {
    (void) reserved;
    g_vm = vm;
    return JNI_VERSION_1_6;
}

static JNIEnv *ra_env(void) {
    JNIEnv *env = NULL;
    if (g_vm) (*g_vm)->GetEnv(g_vm, (void **) &env, JNI_VERSION_1_6);
    return env;
}

static jstring new_string(JNIEnv *env, const char *text) {
    return text ? (*env)->NewStringUTF(env, text) : NULL;
}

static void drop(JNIEnv *env, jobject object) {
    if (object) (*env)->DeleteLocalRef(env, object);
}

static jobjectArray new_array(JNIEnv *env, const ra_lines_t *lines) {
    if (!lines) return NULL;
    jclass strCls = (*env)->FindClass(env, "java/lang/String");
    jobjectArray arr = (*env)->NewObjectArray(env, (jsize) lines->count, strCls, NULL);
    for (uint32_t i = 0; arr && i < lines->count; i++) {
        jstring s = (*env)->NewStringUTF(env, lines->lines[i]);
        (*env)->SetObjectArrayElement(env, arr, (jsize) i, s);
        (*env)->DeleteLocalRef(env, s);
    }
    (*env)->DeleteLocalRef(env, strCls);
    return arr;
}

static int on_server_call(void *handle, const char *url, const char *post, const char *content_type) {
    JNIEnv *env = ra_env();
    if (!env || !g_cls) return 0;
    jstring jurl = (*env)->NewStringUTF(env, url);
    jstring jpost = new_string(env, post);
    jstring jtype = new_string(env, content_type);
    (*env)->CallStaticVoidMethod(env, g_cls, mid_serverCall, (jlong) (uintptr_t) handle, jurl, jpost, jtype);
    drop(env, jurl);
    drop(env, jpost);
    drop(env, jtype);
    return 1;
}

static void on_result(jmethodID method, int result, const char *error) {
    JNIEnv *env = ra_env();
    if (!env || !g_cls) return;
    jstring err = new_string(env, error);
    (*env)->CallStaticVoidMethod(env, g_cls, method, (jint) result, err);
    drop(env, err);
}

static void on_login(int result, const char *error) { on_result(mid_onLogin, result, error); }
static void on_load(int result, const char *error) { on_result(mid_onLoad, result, error); }

static void on_event(int type, int id, int points, const char *title, const char *description, const char *badge) {
    JNIEnv *env = ra_env();
    if (!env || !g_cls) return;
    jstring jtitle = new_string(env, title), jdesc = new_string(env, description), jbadge = new_string(env, badge);
    (*env)->CallStaticVoidMethod(env, g_cls, mid_onEvent, (jint) type, (jint) id, (jint) points, jtitle, jdesc, jbadge);
    drop(env, jtitle);
    drop(env, jdesc);
    drop(env, jbadge);
}

static void on_leaderboard(int type, int id, int tracker, int rank, int total, const char *title, const char *value,
                           const char *best) {
    JNIEnv *env = ra_env();
    if (!env || !g_cls) return;
    jstring jtitle = new_string(env, title), jvalue = new_string(env, value), jbest = new_string(env, best);
    (*env)->CallStaticVoidMethod(env, g_cls, mid_onLbEvent, (jint) type, (jint) id, (jint) tracker, (jint) rank,
                                 (jint) total, jtitle, jvalue, jbest);
    drop(env, jtitle);
    drop(env, jvalue);
    drop(env, jbest);
}

static void on_entries(int nonce, int result, int user_index, int total, const ra_lines_t *lines, const char *error) {
    JNIEnv *env = ra_env();
    if (!env || !g_cls) return;
    jobjectArray arr = new_array(env, lines);
    jstring err = new_string(env, error);
    (*env)->CallStaticVoidMethod(env, g_cls, mid_onLbEntries, (jint) nonce, (jint) result, (jint) user_index,
                                 (jint) total, arr, err);
    drop(env, arr);
    drop(env, err);
}

static const ra_core_callbacks_t g_callbacks = {
    .read_memory = ra_read_memory, .server_call = on_server_call, .login = on_login, .load = on_load,
    .event = on_event, .leaderboard = on_leaderboard, .entries = on_entries,
};

JNIEXPORT jboolean JNICALL
Java_com_seedlessds_app_ra_RaNative_raInit(JNIEnv *env, jobject thiz) {
    if (ra_core_exists()) return JNI_TRUE;
    jclass clazz = (*env)->GetObjectClass(env, thiz);
    mid_serverCall = (*env)->GetStaticMethodID(env, clazz, "doServerCall", "(JLjava/lang/String;Ljava/lang/String;Ljava/lang/String;)V");
    mid_onLogin = (*env)->GetStaticMethodID(env, clazz, "onLoginResult", "(ILjava/lang/String;)V");
    mid_onLoad = (*env)->GetStaticMethodID(env, clazz, "onLoadResult", "(ILjava/lang/String;)V");
    mid_onEvent = (*env)->GetStaticMethodID(env, clazz, "onEvent", "(IIILjava/lang/String;Ljava/lang/String;Ljava/lang/String;)V");
    mid_onLbEvent = (*env)->GetStaticMethodID(env, clazz, "onLbEvent", "(IIIIILjava/lang/String;Ljava/lang/String;Ljava/lang/String;)V");
    mid_onLbEntries = (*env)->GetStaticMethodID(env, clazz, "onLbEntries", "(IIII[Ljava/lang/String;Ljava/lang/String;)V");
    if (!mid_serverCall || !mid_onLogin || !mid_onLoad || !mid_onEvent || !mid_onLbEvent || !mid_onLbEntries) {
        LOGE("raInit: missing method ids"); return JNI_FALSE;
    }
    if (!ra_core_create(&g_callbacks)) { LOGE("raInit: rc_client_create failed"); return JNI_FALSE; }
    g_cls = (*env)->NewGlobalRef(env, clazz);
    LOGI("raInit: rc_client created (softcore)");
    return JNI_TRUE;
}

JNIEXPORT void JNICALL
Java_com_seedlessds_app_ra_RaNative_raSetHost(JNIEnv *env, jclass c, jstring host) {
    (void) c;
    if (!host) { ra_core_set_host(NULL); return; }
    const char *h = (*env)->GetStringUTFChars(env, host, NULL);
    if (!h) return;
    ra_core_set_host(h);
    (*env)->ReleaseStringUTFChars(env, host, h);
}

JNIEXPORT void JNICALL
Java_com_seedlessds_app_ra_RaNative_raLoginPassword(JNIEnv *env, jclass c, jstring user, jstring pass) {
    (void) c;
    const char *u = (*env)->GetStringUTFChars(env, user, NULL);
    const char *p = (*env)->GetStringUTFChars(env, pass, NULL);
    ra_core_login_password(u, p);
    (*env)->ReleaseStringUTFChars(env, user, u);
    (*env)->ReleaseStringUTFChars(env, pass, p);
}

JNIEXPORT void JNICALL
Java_com_seedlessds_app_ra_RaNative_raLoginToken(JNIEnv *env, jclass c, jstring user, jstring token) {
    (void) c;
    const char *u = (*env)->GetStringUTFChars(env, user, NULL);
    const char *t = (*env)->GetStringUTFChars(env, token, NULL);
    ra_core_login_token(u, t);
    (*env)->ReleaseStringUTFChars(env, user, u);
    (*env)->ReleaseStringUTFChars(env, token, t);
}

JNIEXPORT void JNICALL
Java_com_seedlessds_app_ra_RaNative_raServerResponse(JNIEnv *env, jclass c, jlong handle, jint status, jbyteArray body) {
    (void) c;
    jbyte *buf = NULL; jsize len = 0;
    if (!handle) return;
    if (body) { len = (*env)->GetArrayLength(env, body); buf = (*env)->GetByteArrayElements(env, body, NULL); }
    ra_core_answer((void *) (uintptr_t) handle, (int) status, (const char *) buf, (size_t) len);
    if (body) (*env)->ReleaseByteArrayElements(env, body, buf, JNI_ABORT);
}

JNIEXPORT void JNICALL
Java_com_seedlessds_app_ra_RaNative_raLoadGame(JNIEnv *env, jclass c, jint consoleId, jstring path) {
    (void) c;
    const char *fp = (*env)->GetStringUTFChars(env, path, NULL);
    ra_core_load_path((uint32_t) consoleId, fp);
    (*env)->ReleaseStringUTFChars(env, path, fp);
}

JNIEXPORT void JNICALL
Java_com_seedlessds_app_ra_RaNative_raLoadGameFd(JNIEnv *env, jclass c, jint consoleId, jint fd) {
    (void) env; (void) c;
    if (!ra_core_exists()) return;
    LOGI("raLoadGameFd: hashing fd=%d", (int) fd);
    ra_core_load_fd((uint32_t) consoleId, (int) fd);
}

JNIEXPORT void JNICALL
Java_com_seedlessds_app_ra_RaNative_raLoadGameHash(JNIEnv *env, jclass c, jstring hash) {
    (void) c;
    const char *value = (*env)->GetStringUTFChars(env, hash, NULL);
    if (!value) return;
    ra_core_load_hash(value);
    (*env)->ReleaseStringUTFChars(env, hash, value);
}

JNIEXPORT void JNICALL Java_com_seedlessds_app_ra_RaNative_raUnloadGame(JNIEnv *e, jclass c) {
    (void) e; (void) c; ra_core_unload();
}
JNIEXPORT void JNICALL Java_com_seedlessds_app_ra_RaNative_raDoFrame(JNIEnv *e, jclass c) {
    (void) e; (void) c; ra_core_frame();
}
JNIEXPORT void JNICALL Java_com_seedlessds_app_ra_RaNative_raReset(JNIEnv *e, jclass c) {
    (void) e; (void) c; ra_core_reset();
}
JNIEXPORT void JNICALL Java_com_seedlessds_app_ra_RaNative_raIdle(JNIEnv *e, jclass c) {
    (void) e; (void) c; ra_core_idle();
}
JNIEXPORT void JNICALL Java_com_seedlessds_app_ra_RaNative_raLogout(JNIEnv *e, jclass c) {
    (void) e; (void) c; ra_core_logout();
}

JNIEXPORT void JNICALL
Java_com_seedlessds_app_ra_RaNative_raSetToggles(JNIEnv *e, jclass c, jboolean spectator, jboolean unofficial, jboolean encore) {
    (void) e; (void) c;
    ra_core_set_toggles(spectator, unofficial, encore);
}

JNIEXPORT jstring JNICALL Java_com_seedlessds_app_ra_RaNative_raGetToken(JNIEnv *env, jclass c) {
    (void) c;
    return new_string(env, ra_core_token());
}
JNIEXPORT jstring JNICALL Java_com_seedlessds_app_ra_RaNative_raGetUsername(JNIEnv *env, jclass c) {
    (void) c;
    return new_string(env, ra_core_username());
}
JNIEXPORT jint JNICALL Java_com_seedlessds_app_ra_RaNative_raGetScore(JNIEnv *env, jclass c) {
    (void) env; (void) c;
    return (jint) ra_core_score();
}

JNIEXPORT jint JNICALL Java_com_seedlessds_app_ra_RaNative_raGetHardcoreScore(JNIEnv *env, jclass c) {
    (void) env; (void) c;
    return (jint) ra_core_hardcore_score();
}

JNIEXPORT jstring JNICALL Java_com_seedlessds_app_ra_RaNative_raRichPresence(JNIEnv *env, jclass c) {
    (void) c;
    char buf[256];
    return new_string(env, ra_core_rich_presence(buf, sizeof(buf)));
}

JNIEXPORT jstring JNICALL Java_com_seedlessds_app_ra_RaNative_raUserAgentClause(JNIEnv *env, jclass c) {
    (void) c;
    char buf[128];
    return new_string(env, ra_core_user_agent(buf, sizeof(buf)));
}

JNIEXPORT jstring JNICALL Java_com_seedlessds_app_ra_RaNative_raGameSummary(JNIEnv *env, jclass c) {
    (void) c;
    char buf[512];
    return new_string(env, ra_core_game_summary(buf, sizeof(buf)));
}

JNIEXPORT jstring JNICALL Java_com_seedlessds_app_ra_RaNative_raUserAvatar(JNIEnv *env, jclass c) {
    (void) c;
    char buf[256];
    return new_string(env, ra_core_avatar(buf, sizeof(buf)));
}

JNIEXPORT jobjectArray JNICALL
Java_com_seedlessds_app_ra_RaNative_raAchievementList(JNIEnv *env, jclass c, jint category, jint grouping) {
    (void) c;
    ra_lines_t *lines = ra_core_achievements((int) category, (int) grouping);
    jobjectArray arr = new_array(env, lines);
    ra_core_free_lines(lines);
    return arr;
}

JNIEXPORT jboolean JNICALL
Java_com_seedlessds_app_ra_RaNative_raHasLeaderboards(JNIEnv *env, jclass c) {
    (void) env; (void) c;
    return ra_core_has_leaderboards() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jobjectArray JNICALL
Java_com_seedlessds_app_ra_RaNative_raLeaderboardList(JNIEnv *env, jclass c, jint grouping) {
    (void) c;
    ra_lines_t *lines = ra_core_leaderboards((int) grouping);
    jobjectArray arr = new_array(env, lines);
    ra_core_free_lines(lines);
    return arr;
}

JNIEXPORT void JNICALL
Java_com_seedlessds_app_ra_RaNative_raFetchLbEntries(JNIEnv *env, jclass c, jint lbId, jint count, jboolean aroundUser, jint nonce) {
    (void) env; (void) c;
    ra_core_fetch_entries((uint32_t) lbId, (uint32_t) count, aroundUser, (int) nonce);
}

JNIEXPORT jbyteArray JNICALL
Java_com_seedlessds_app_ra_RaNative_raSerializeProgress(JNIEnv *env, jclass c) {
    (void) c;
    size_t size = ra_core_progress_size();
    if (size == 0) return NULL;
    jbyteArray arr = (*env)->NewByteArray(env, (jsize) size);
    if (!arr) return NULL;
    jbyte *buf = (*env)->GetByteArrayElements(env, arr, NULL);
    if (!buf) return NULL;
    int rc = ra_core_save_progress((uint8_t *) buf, size);
    (*env)->ReleaseByteArrayElements(env, arr, buf, 0);
    if (rc != 0) return NULL;
    return arr;
}

JNIEXPORT jboolean JNICALL
Java_com_seedlessds_app_ra_RaNative_raDeserializeProgress(JNIEnv *env, jclass c, jbyteArray data) {
    (void) c;
    if (!ra_core_exists()) return JNI_FALSE;
    if (!data) {
        ra_core_load_progress(NULL, 0);
        return JNI_TRUE;
    }
    jsize len = (*env)->GetArrayLength(env, data);
    jbyte *buf = (*env)->GetByteArrayElements(env, data, NULL);
    if (!buf) return JNI_FALSE;
    int rc = ra_core_load_progress((const uint8_t *) buf, (size_t) len);
    (*env)->ReleaseByteArrayElements(env, data, buf, JNI_ABORT);
    return (rc == 0) ? JNI_TRUE : JNI_FALSE;
}
