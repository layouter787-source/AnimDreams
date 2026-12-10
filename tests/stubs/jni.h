// Stub mínimo para checar sintaxe fora do Android (assinaturas iguais às do NDK).
#pragma once
#include <cstdint>
typedef int32_t jint; typedef int64_t jlong; typedef float jfloat; typedef double jdouble; typedef uint8_t jboolean; typedef int8_t jbyte; typedef jint jsize;
struct _jobject {}; typedef _jobject* jobject; typedef jobject jclass; typedef jobject jstring;
typedef jobject jarray; typedef jarray jbyteArray; typedef jarray jintArray; typedef jarray jdoubleArray;
#define JNIEXPORT __attribute__((visibility("default")))
#define JNICALL
#define JNI_TRUE 1
#define JNI_FALSE 0
struct JNIEnv {
  jsize GetArrayLength(jarray);
  void GetByteArrayRegion(jbyteArray, jsize, jsize, jbyte*);
  void GetDoubleArrayRegion(jdoubleArray, jsize, jsize, jdouble*);
  jbyteArray NewByteArray(jsize);
  void SetByteArrayRegion(jbyteArray, jsize, jsize, const jbyte*);
  jintArray NewIntArray(jsize);
  void SetIntArrayRegion(jintArray, jsize, jsize, const jint*);
};
