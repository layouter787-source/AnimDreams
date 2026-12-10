package com.animadreams

import androidx.compose.foundation.layout.size
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.annotation.DrawableRes

val Bg = Color(0xFFF4F5F8)
val Panel = Color(0xFFFFFFFF)
val Ink = Color(0xFF1B1D24)
val Muted = Color(0xFF8A8F9C)
val Line = Color(0xFFE6E8EE)
val Accent = Color(0xFFFF3B6B)
val TrackColors = listOf(Color(0xFF4F7CFF), Color(0xFFF0A34A), Color(0xFF3FD0A0), Color(0xFFFF6B9A), Color(0xFFA07BFF), Color(0xFF39B8E6))

@Composable
fun AnimaTheme(content: @Composable () -> Unit) {
    MaterialTheme(
        colorScheme = lightColorScheme(
            primary = Accent,
            onPrimary = Color.White,
            surface = Panel,
            background = Bg,
            onSurface = Ink,
        ),
        content = content,
    )
}

enum class Ic {
    Back, Play, Pause, Prev, Next, Plus, Undo, Redo, Brush, Smudge, Eraser,
    Layers, Onion, Lasso, Share, Trash, Copy, Cut, Paste, Diamond, Movie,
    Pencil, Split, Check, More,
}

@DrawableRes
private fun iconRes(ic: Ic): Int = when (ic) {
    Ic.Back -> R.drawable.ic_ms_arrow_back
    Ic.Play -> R.drawable.ic_ms_play_arrow
    Ic.Pause -> R.drawable.ic_ms_pause
    Ic.Prev -> R.drawable.ic_ms_skip_previous
    Ic.Next -> R.drawable.ic_ms_skip_next
    Ic.Plus -> R.drawable.ic_ms_add
    Ic.Undo -> R.drawable.ic_ms_undo
    Ic.Redo -> R.drawable.ic_ms_redo
    Ic.Brush -> R.drawable.ic_ms_brush
    Ic.Smudge -> R.drawable.ic_ms_blur_on
    Ic.Eraser -> R.drawable.ic_ms_ink_eraser
    Ic.Layers -> R.drawable.ic_ms_layers
    Ic.Onion -> R.drawable.ic_ms_animation
    Ic.Lasso -> R.drawable.ic_ms_gesture
    Ic.Share -> R.drawable.ic_ms_share
    Ic.Trash -> R.drawable.ic_ms_delete
    Ic.Copy -> R.drawable.ic_ms_content_copy
    Ic.Cut -> R.drawable.ic_ms_content_cut
    Ic.Paste -> R.drawable.ic_ms_content_paste
    Ic.Diamond -> R.drawable.ic_ms_diamond
    Ic.Movie -> R.drawable.ic_ms_movie
    Ic.Pencil -> R.drawable.ic_ms_edit
    Ic.Split -> R.drawable.ic_ms_call_split
    Ic.Check -> R.drawable.ic_ms_check
    Ic.More -> R.drawable.ic_ms_more_vert
}

@Composable
fun Ico(ic: Ic, modifier: Modifier = Modifier, tint: Color = Ink, size: Dp = 22.dp) {
    Icon(
        painter = painterResource(iconRes(ic)),
        contentDescription = null,
        tint = tint,
        modifier = modifier.size(size),
    )
}

@Composable
fun IcBtn(
    ic: Ic,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
    enabled: Boolean = true,
    tint: Color = Ink,
    box: Dp = 42.dp,
) {
    IconButton(
        onClick = onClick,
        modifier = modifier.size(box),
        enabled = enabled,
    ) {
        Ico(ic, tint = if (enabled) tint else tint.copy(alpha = 0.3f))
    }
}
