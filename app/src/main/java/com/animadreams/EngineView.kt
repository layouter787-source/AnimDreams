package com.animadreams

import android.content.Context
import android.view.MotionEvent
import android.view.SurfaceHolder
import android.view.SurfaceView

// A SurfaceView só repassa superfície e toques; o desenho (OpenGL ES) acontece no C++.
class EngineSurface(context: Context) : SurfaceView(context), SurfaceHolder.Callback {
    init { holder.addCallback(this) }

    override fun surfaceCreated(holder: SurfaceHolder) = nativeSurfaceCreated(holder.surface)
    override fun surfaceChanged(holder: SurfaceHolder, format: Int, width: Int, height: Int) = nativeSurfaceChanged(width, height)
    override fun surfaceDestroyed(holder: SurfaceHolder) = nativeSurfaceDestroyed()

    override fun onTouchEvent(e: MotionEvent): Boolean {
        when (e.actionMasked) {
            MotionEvent.ACTION_DOWN -> { requestUnbufferedDispatch(e); send(0, e, 0) }
            MotionEvent.ACTION_POINTER_DOWN -> send(0, e, e.actionIndex)
            MotionEvent.ACTION_MOVE -> {
                for (h in 0 until e.historySize) for (i in 0 until e.pointerCount)
                    sendSample(1, e, i, e.getHistoricalX(i, h), e.getHistoricalY(i, h),
                        e.getHistoricalPressure(i, h), e.getHistoricalEventTime(h), h)
                for (i in 0 until e.pointerCount) send(1, e, i)
            }
            MotionEvent.ACTION_UP, MotionEvent.ACTION_POINTER_UP -> send(2, e, e.actionIndex)
            MotionEvent.ACTION_CANCEL -> for (i in 0 until e.pointerCount) send(3, e, i)
        }
        return true
    }

    private fun send(action: Int, e: MotionEvent, i: Int) =
        sendSample(action, e, i, e.getX(i), e.getY(i), e.getPressure(i), e.eventTime, null)

    private fun sendSample(action: Int, e: MotionEvent, i: Int, x: Float, y: Float,
                           pressure: Float, timeMs: Long, historyPosition: Int?) {
        val tilt = (historyPosition?.let { e.getHistoricalAxisValue(MotionEvent.AXIS_TILT, i, it) }
            ?: e.getAxisValue(MotionEvent.AXIS_TILT, i)).coerceIn(0f, 1.5707f)
        val orientation = historyPosition?.let { e.getHistoricalAxisValue(MotionEvent.AXIS_ORIENTATION, i, it) }
            ?: e.getAxisValue(MotionEvent.AXIS_ORIENTATION, i)
        val tangential = (historyPosition?.let { e.getHistoricalAxisValue(MotionEvent.AXIS_TANGENTIAL_PRESSURE, i, it) }
            ?: e.getAxisValue(MotionEvent.AXIS_TANGENTIAL_PRESSURE, i)).coerceIn(-1f, 1f)
        val magnitude = kotlin.math.sin(tilt)
        nativeTouch(action, e.getPointerId(i), x, y, pressure, e.getToolType(i),
            kotlin.math.sin(orientation) * magnitude, kotlin.math.cos(orientation) * magnitude,
            orientation, tangential, timeMs)
    }
}
