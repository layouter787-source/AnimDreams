package com.animadreams

import android.os.Bundle
import android.util.Log
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue

class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        System.loadLibrary("animadreams")
        nativeInit(filesDir.absolutePath.toByteArray())
        enableEdgeToEdge()
        setContent { AnimaTheme { App() } }
    }

    override fun onPause() {
        nativeSave()
        super.onPause()
    }

    override fun onDestroy() {
        if (isFinishing) nativeShutdown()
        super.onDestroy()
    }
}

@Composable
fun App() {
    var screen by remember { mutableIntStateOf(0) }
    if (screen == 0) Theater(
        onOpen = { path -> if (nativeOpenMovie(path.toByteArray())) screen = 1 },
        onCreated = { path -> Log.i("AMATCH_DIAG", "NAV: editor requested; pathLength=${path.length}"); screen = 1 },
    ) else Editor(onExit = { nativeCloseMovie(); screen = 0 })
}
