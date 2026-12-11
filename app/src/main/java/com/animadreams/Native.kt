@file:JvmName("Native")

package com.animadreams

import android.view.Surface

// Ponte JNI: toda a lógica vive em C++ (libanimadreams.so). Strings viajam como UTF-8.
external fun nativeInit(dir: ByteArray)
external fun nativeShutdown()
external fun nativeSurfaceCreated(surface: Surface)
external fun nativeSurfaceChanged(w: Int, h: Int)
external fun nativeSurfaceDestroyed()
external fun nativeTouch(
    action: Int, pointer: Int, x: Float, y: Float, pressure: Float, toolType: Int,
    tiltX: Float, tiltY: Float, rotation: Float, tangentialPressure: Float, timeMs: Long
)
external fun nativeCommand(name: ByteArray, str: ByteArray, args: DoubleArray): Boolean
external fun nativeState(): ByteArray
external fun nativeMovies(): ByteArray
external fun nativeCreateMovie(name: ByteArray, w: Int, h: Int, fps: Int, flip: Boolean): ByteArray
external fun nativeOpenMovie(path: ByteArray): Boolean
external fun nativeCloseMovie()
external fun nativeDeleteMovie(path: ByteArray): Boolean
external fun nativeVersion(): Long
external fun nativeTransport(): IntArray
external fun nativeThumb(art: Int, height: Int): IntArray?
external fun nativeExportPng(dir: ByteArray): Boolean
external fun nativeExportMp4(path: ByteArray, kbps: Int): Boolean
external fun nativeSave(): Boolean
external fun nativeBrushPreview(preset: Int): IntArray?
external fun nativeBrushCatalog(): ByteArray
external fun nativeBrushPreviewById(brushId: ByteArray): IntArray?

object Core {
    fun cmd(name: String, vararg a: Number): Boolean =
        nativeCommand(name.toByteArray(), ByteArray(0), DoubleArray(a.size) { a[it].toDouble() })

    fun text(name: String, s: String, vararg a: Number): Boolean =
        nativeCommand(name.toByteArray(), s.toByteArray(), DoubleArray(a.size) { a[it].toDouble() })

    fun movies(): List<MovieItem> = parseMovies(String(nativeMovies()))
    fun ui(): Ui {
        val v = nativeVersion()  // lê a versão ANTES do estado: nunca perde uma atualização
        return parseUi(String(nativeState()), v)
    }
}
