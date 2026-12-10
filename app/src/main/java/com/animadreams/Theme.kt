package com.animadreams

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.StrokeJoin
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp

val Bg = Color(0xFFF4F5F8)
val Panel = Color(0xFFFFFFFF)
val Ink = Color(0xFF1B1D24)
val Muted = Color(0xFF8A8F9C)
val Line = Color(0xFFE6E8EE)
val Accent = Color(0xFFFF3B6B)
val TrackColors = listOf(Color(0xFF4F7CFF), Color(0xFFF0A34A), Color(0xFF3FD0A0), Color(0xFFFF6B9A), Color(0xFFA07BFF), Color(0xFF39B8E6))

@Composable
fun AnimaTheme(content: @Composable () -> Unit) {
    MaterialTheme(colorScheme = lightColorScheme(primary = Accent, onPrimary = Color.White, surface = Panel, background = Bg, onSurface = Ink), content = content)
}

enum class Ic { Back, Play, Pause, Prev, Next, Plus, Undo, Redo, Brush, Smudge, Eraser, Layers, Onion, Lasso, Share, Trash, Copy, Cut, Paste, Diamond, Movie, Pencil, Split, Check }

// Ícones vetoriais próprios (traço arredondado, grade 24): sem dependência de bibliotecas de ícones.
@Composable
fun Ico(ic: Ic, modifier: Modifier = Modifier, tint: Color = Ink, size: Dp = 22.dp) {
    Canvas(modifier.size(size)) {
        val s = this.size.minDimension / 24f
        val st = Stroke(width = 2f * s, cap = StrokeCap.Round, join = StrokeJoin.Round)
        fun ln(a: Float, b: Float, c: Float, d: Float) = drawLine(tint, Offset(a * s, b * s), Offset(c * s, d * s), 2f * s, StrokeCap.Round)
        fun Path.m(x: Float, y: Float) = moveTo(x * s, y * s)
        fun Path.l(x: Float, y: Float) = lineTo(x * s, y * s)
        fun path(f: Path.() -> Unit) = drawPath(Path().apply(f), tint, style = st)
        fun fillPath(f: Path.() -> Unit) = drawPath(Path().apply(f), tint)
        fun circ(x: Float, y: Float, r: Float, fill: Boolean = false) =
            if (fill) drawCircle(tint, r * s, Offset(x * s, y * s)) else drawCircle(tint, r * s, Offset(x * s, y * s), style = st)
        when (ic) {
            Ic.Back -> path { m(15f, 5f); l(8f, 12f); l(15f, 19f) }
            Ic.Play -> fillPath { m(8f, 5f); l(19f, 12f); l(8f, 19f); close() }
            Ic.Pause -> { ln(9f, 5f, 9f, 19f); ln(15f, 5f, 15f, 19f) }
            Ic.Prev -> { path { m(15f, 5f); l(8f, 12f); l(15f, 19f) }; ln(5f, 5f, 5f, 19f) }
            Ic.Next -> { path { m(9f, 5f); l(16f, 12f); l(9f, 19f) }; ln(19f, 5f, 19f, 19f) }
            Ic.Plus -> { ln(12f, 5f, 12f, 19f); ln(5f, 12f, 19f, 12f) }
            Ic.Undo -> path { m(9f, 6f); l(4f, 11f); l(9f, 16f); m(4f, 11f); l(14f, 11f); cubicTo(18f * s, 11f * s, 20f * s, 14f * s, 20f * s, 18f * s) }
            Ic.Redo -> path { m(15f, 6f); l(20f, 11f); l(15f, 16f); m(20f, 11f); l(10f, 11f); cubicTo(6f * s, 11f * s, 4f * s, 14f * s, 4f * s, 18f * s) }
            Ic.Brush -> { path { m(4f, 20f); cubicTo(4f * s, 15f * s, 8f * s, 14f * s, 10f * s, 16f * s); cubicTo(10f * s, 19f * s, 7f * s, 20f * s, 4f * s, 20f * s) }; ln(10f, 15f, 20f, 5f) }
            Ic.Smudge -> { path { m(5f, 18f); cubicTo(9f * s, 8f * s, 13f * s, 8f * s, 19f * s, 5f * s) }; path { m(5f, 18f); l(14f, 18f) } }
            Ic.Eraser -> { path { m(4f, 15f); l(13f, 5f); l(20f, 11f); l(12f, 20f); l(7f, 20f); close() }; ln(9f, 9f, 16f, 15f) }
            Ic.Layers -> { path { m(12f, 4f); l(21f, 9f); l(12f, 14f); l(3f, 9f); close() }; path { m(3f, 14f); l(12f, 19f); l(21f, 14f) } }
            Ic.Onion -> { circ(9f, 12f, 6f); circ(15f, 12f, 6f) }
            Ic.Lasso -> path { m(5f, 12f); cubicTo(5f * s, 5f * s, 19f * s, 5f * s, 19f * s, 11f * s); cubicTo(19f * s, 16f * s, 9f * s, 17f * s, 9f * s, 13f * s); m(9f, 13f); l(7f, 20f) }
            Ic.Share -> { path { m(12f, 15f); l(12f, 4f); m(8f, 8f); l(12f, 4f); l(16f, 8f) }; path { m(5f, 12f); l(5f, 20f); l(19f, 20f); l(19f, 12f) } }
            Ic.Trash -> { path { m(5f, 7f); l(19f, 7f); m(9f, 7f); l(9f, 4f); l(15f, 4f); l(15f, 7f) }; path { m(7f, 7f); l(8f, 20f); l(16f, 20f); l(17f, 7f) } }
            Ic.Copy -> { path { m(8f, 8f); l(19f, 8f); l(19f, 20f); l(8f, 20f); close() }; path { m(5f, 16f); l(5f, 4f); l(15f, 4f) } }
            Ic.Cut -> { circ(7f, 17f, 3f); circ(17f, 17f, 3f); ln(9f, 15f, 18f, 4f); ln(15f, 15f, 6f, 4f) }
            Ic.Paste -> { path { m(8f, 5f); l(5f, 5f); l(5f, 20f); l(19f, 20f); l(19f, 5f); l(16f, 5f) }; path { m(8f, 3f); l(16f, 3f); l(16f, 7f); l(8f, 7f); close() } }
            Ic.Diamond -> fillPath { m(12f, 4f); l(20f, 12f); l(12f, 20f); l(4f, 12f); close() }
            Ic.Movie -> { path { m(4f, 6f); l(20f, 6f); l(20f, 18f); l(4f, 18f); close() }; ln(8f, 6f, 8f, 18f); ln(16f, 6f, 16f, 18f) }
            Ic.Pencil -> path { m(4f, 20f); l(5f, 15f); l(16f, 4f); l(20f, 8f); l(9f, 19f); close() }
            Ic.Split -> { ln(12f, 3f, 12f, 21f); path { m(8f, 8f); l(4f, 12f); l(8f, 16f) }; path { m(16f, 8f); l(20f, 12f); l(16f, 16f) } }
            Ic.Check -> path { m(5f, 13f); l(10f, 18f); l(19f, 7f) }
        }
    }
}

@Composable
fun IcBtn(ic: Ic, onClick: () -> Unit, modifier: Modifier = Modifier, enabled: Boolean = true, tint: Color = Ink, box: Dp = 42.dp) {
    Box(modifier.size(box).clip(CircleShape).clickable(enabled = enabled, onClick = onClick), Alignment.Center) {
        Ico(ic, tint = if (enabled) tint else tint.copy(alpha = 0.3f))
    }
}
