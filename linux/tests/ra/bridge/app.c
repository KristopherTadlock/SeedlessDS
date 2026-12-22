/* What ra_client.c finds in the rest of the app: the game's memory. */
#include <fcntl.h>
#include <jni.h>
#include <stdint.h>
#include <string.h>

static uint8_t memory[0x1000];

uint32_t ra_read_memory(uint32_t address, uint8_t *buffer, uint32_t size)
{
    if (address >= sizeof memory)
        return 0;
    if (size > sizeof memory - address)
        size = (uint32_t)sizeof memory - address;
    memcpy(buffer, memory + address, size);
    return size;
}

JNIEXPORT void JNICALL Java_com_seedlessds_app_ra_RaNative_poke(JNIEnv *env, jobject self, jint address, jint value)
{
    (void)env; (void)self;
    memory[address] = (uint8_t)value;
}

JNIEXPORT jint JNICALL Java_com_seedlessds_app_ra_RaNative_openFile(JNIEnv *env, jobject self, jstring path)
{
    (void)self;
    const char *text = (*env)->GetStringUTFChars(env, path, NULL);
    int file = open(text, O_RDONLY);
    (*env)->ReleaseStringUTFChars(env, path, text);
    return file;
}
