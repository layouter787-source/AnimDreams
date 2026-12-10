package com.animadreams

import androidx.compose.foundation.BorderStroke
import android.graphics.Bitmap
import androidx.compose.foundation.Image
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.grid.GridCells
import androidx.compose.foundation.lazy.grid.LazyVerticalGrid
import androidx.compose.foundation.lazy.grid.items
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import androidx.compose.ui.window.Dialog
import androidx.compose.ui.window.DialogProperties

@Composable
fun BrushLibraryDialog(draw: DrawS, onDismiss: () -> Unit) {
    Dialog(onDismissRequest = onDismiss, properties = DialogProperties(usePlatformDefaultWidth = false)) {
        Surface(
            Modifier.fillMaxWidth(0.94f).widthIn(max = 460.dp).heightIn(max = 420.dp),
            shape = RoundedCornerShape(24.dp),
            color = Panel,
            shadowElevation = 18.dp,
        ) {
            Column(Modifier.padding(12.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
                    Spacer(Modifier.weight(1f))
                    IcBtn(Ic.Check, onDismiss, box = 34.dp, tint = Muted)
                }
                LazyVerticalGrid(
                    columns = GridCells.Fixed(4),
                    modifier = Modifier.height(300.dp).fillMaxWidth(),
                    horizontalArrangement = Arrangement.spacedBy(7.dp),
                    verticalArrangement = Arrangement.spacedBy(7.dp),
                ) {
                    items((0..18).toList()) { id ->
                        BrushPresetTile(id = id, selected = draw.preset == id) {
                            Core.cmd("brushPreset", id)
                            onDismiss()
                        }
                    }
                }
                Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    IcBtn(
                        Ic.Diamond,
                        { Core.cmd("stabilizer", if (draw.stabilizer == 1) 0 else 1) },
                        tint = if (draw.stabilizer == 1) Accent else Muted,
                        box = 34.dp,
                    )
                    if (draw.stabilizer == 1) {
                        Slider(
                            draw.smoothing,
                            { Core.cmd("brushSmoothing", it) },
                            modifier = Modifier.weight(1f),
                            valueRange = 0f..1f,
                            colors = SliderDefaults.colors(thumbColor = Accent, activeTrackColor = Accent),
                        )
                    }
                }
            }
        }
    }
}

@Composable
private fun BrushPresetTile(id: Int, selected: Boolean, onClick: () -> Unit) {
    var preview by remember(id) { mutableStateOf<ImageBitmap?>(null) }

    LaunchedEffect(id) {
        preview = withContext(Dispatchers.Default) {
            val data = nativeBrushPreview(id)
            if (data == null || data.size < 2) {
                null
            } else {
                val width = data[0]
                val colors = data.copyOfRange(1, data.size)
                if (width <= 0 || colors.isEmpty() || colors.size % width != 0) {
                    null
                } else {
                    Bitmap.createBitmap(
                        colors,
                        width,
                        colors.size / width,
                        Bitmap.Config.ARGB_8888,
                    ).asImageBitmap()
                }
            }
        }
    }

    Surface(
        Modifier.fillMaxWidth().height(54.dp).clickable(onClick = onClick),
        shape = RoundedCornerShape(13.dp),
        color = if (selected) Accent.copy(alpha = 0.12f) else Color(0xFFF0F1F5),
        border = BorderStroke(if (selected) 2.dp else 1.dp, if (selected) Accent else Line),
    ) {
        Box(
            Modifier.fillMaxSize().padding(horizontal = 5.dp, vertical = 7.dp),
            contentAlignment = Alignment.Center,
        ) {
            val image = preview
            if (image != null) {
                Image(
                    bitmap = image,
                    contentDescription = null,
                    modifier = Modifier.fillMaxSize(),
                    contentScale = ContentScale.Fit,
                )
            }
        }
    }
}
