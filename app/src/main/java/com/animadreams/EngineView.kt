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
                    nativeTouch(1, e.getPointerId(i), e.getHistoricalX(i, h), e.getHistoricalY(i, h), e.getHistoricalPressure(i, h), e.getToolType(i))
                for (i in 0 until e.pointerCount) send(1, e, i)
            }
            MotionEvent.ACTION_UP, MotionEvent.ACTION_POINTER_UP -> send(2, e, e.actionIndex)
            MotionEvent.ACTION_CANCEL -> for (i in 0 until e.pointerCount) send(3, e, i)
        }
        return true
    }

    private fun send(action: Int, e: MotionEvent, i: Int) =
        nativeTouch(action, e.getPointerId(i), e.getX(i), e.getY(i), e.getPressure(i), e.getToolType(i))
}
