package com.animadreams

import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.grid.GridCells
import androidx.compose.foundation.lazy.grid.LazyVerticalGrid
import androidx.compose.foundation.lazy.grid.items
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.*
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.unit.dp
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
                    Ico(Ic.Brush, tint = Accent, size = 20.dp)
                    Spacer(Modifier.weight(1f))
                    IcBtn(Ic.Check, onDismiss, box = 34.dp, tint = Muted)
                }
                LazyVerticalGrid(
                    columns = GridCells.Fixed(4),
                    modifier = Modifier.height(300.dp).fillMaxWidth(),
                    horizontalArrangement = Arrangement.spacedBy(7.dp),
                    verticalArrangement = Arrangement.spacedBy(7.dp),
                ) {
                    items((0..20).toList()) { id ->
                        BrushPresetTile(id = id, selected = draw.preset == id) {
                            Core.cmd("brushPreset", id)
                            onDismiss()
                        }
                    }
                }
                Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    IcBtn(
                        Ic.Smudge,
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
    Surface(
        Modifier.fillMaxWidth().height(54.dp).clickable(onClick = onClick),
        shape = RoundedCornerShape(13.dp),
        color = if (selected) Accent.copy(alpha = 0.12f) else Color(0xFFF0F1F5),
        border = BorderStroke(if (selected) 2.dp else 1.dp, if (selected) Accent else Line),
    ) {
        Canvas(Modifier.fillMaxSize().padding(8.dp)) {
            val center = size.height * 0.5f
            val left = size.width * 0.12f
            val right = size.width * 0.88f
            val width = when (id) {
                0, 6, 16, 17 -> 3.2f
                1, 2, 7 -> 5.5f
                3, 5, 15 -> 9f
                4, 8, 9, 14 -> 12f
                10, 11, 12, 13, 18 -> 4.5f
                19 -> 8f
                else -> 10f
            }
            val tone = when (id) {
                4, 6, 7, 8, 9 -> Accent
                10, 11, 12, 13 -> Color(0xFF4D9B70)
                14, 15 -> Color(0xFF6F9FD1)
                19 -> Muted
                else -> Ink
            }
            val alpha = when (id) {
                0, 4, 6, 14, 15, 17 -> 0.42f
                3, 5, 8, 9 -> 0.72f
                else -> 0.95f
            }
            if (id in setOf(4, 6, 7, 14, 15, 20)) {
                drawLine(tone.copy(alpha = alpha * 0.22f), Offset(left, center), Offset(right, center), width * 2.6f, cap = StrokeCap.Round)
            }
            drawLine(tone.copy(alpha = alpha), Offset(left, center), Offset(right, center), width, cap = StrokeCap.Round)
            when (id) {
                8, 9 -> {
                    for (i in 0..4) {
                        val x = left + (right - left) * (i / 4f)
                        val y = center + if (i % 2 == 0) -8f else 8f
                        drawCircle(tone, if (id == 8) 2.5f else 3.5f, Offset(x, y))
                    }
                }
                10, 11, 12, 13 -> {
                    for (i in 0..4) {
                        val x = left + (right - left) * (i / 4f)
                        val sign = if (i % 2 == 0) -1f else 1f
                        drawLine(tone, Offset(x, center), Offset(x + sign * 5f, center - 10f), 2.5f, cap = StrokeCap.Round)
                    }
                }
                14, 15 -> {
                    for (i in 0..3) {
                        val x = left + (right - left) * (i / 3f)
                        drawCircle(tone.copy(alpha = alpha * 0.35f), 7f, Offset(x, center))
                    }
                }
                17 -> {
                    for (i in 0..5) {
                        val x = left + (right - left) * (i / 5f)
                        drawCircle(Color.White, 1.2f, Offset(x, center + if (i % 2 == 0) -1.5f else 1.5f))
                    }
                }
            }
        }
    }
}
