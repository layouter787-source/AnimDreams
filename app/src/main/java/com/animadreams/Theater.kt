package com.animadreams

import android.graphics.BitmapFactory
import androidx.compose.foundation.*
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.grid.GridCells
import androidx.compose.foundation.lazy.grid.LazyVerticalGrid
import androidx.compose.foundation.lazy.grid.items
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp

@Composable
fun Theater(onOpen: (String) -> Unit) {
    var movies by remember { mutableStateOf(Core.movies()) }
    var creating by remember { mutableStateOf(false) }
    var deleting by remember { mutableStateOf<MovieItem?>(null) }
    Column(Modifier.fillMaxSize().background(Bg).systemBarsPadding().padding(24.dp)) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Text("Theater", fontSize = 32.sp, fontWeight = FontWeight.Bold, color = Ink)
            Spacer(Modifier.weight(1f))
            Button(onClick = { creating = true }, colors = ButtonDefaults.buttonColors(containerColor = Accent), shape = RoundedCornerShape(24.dp)) {
                Ico(Ic.Plus, tint = Color.White, size = 18.dp)
                Spacer(Modifier.width(6.dp))
                Text("New Movie")
            }
        }
        Spacer(Modifier.height(20.dp))
        if (movies.isEmpty()) {
            Box(Modifier.fillMaxSize(), Alignment.Center) { Text("Nenhum filme ainda. Toque em New Movie.", color = Muted) }
        } else {
            LazyVerticalGrid(GridCells.Adaptive(230.dp), horizontalArrangement = Arrangement.spacedBy(18.dp), verticalArrangement = Arrangement.spacedBy(18.dp)) {
                items(movies, key = { it.path }) { m -> MovieCard(m, onClick = { onOpen(m.path) }, onLong = { deleting = m }) }
            }
        }
    }
    if (creating) {
        NewMovieDialog(onDismiss = { creating = false }) { name, w, h, fps, flip ->
            creating = false
            val path = String(nativeCreateMovie(name.toByteArray(), w, h, fps, flip))
            if (path.isNotEmpty()) onOpen(path)
        }
    }
    deleting?.let { m ->
        AlertDialog(
            onDismissRequest = { deleting = null },
            title = { Text("Apagar \"${m.name}\"?") },
            text = { Text("O filme será removido do aparelho.") },
            confirmButton = { TextButton({ nativeDeleteMovie(m.path.toByteArray()); movies = Core.movies(); deleting = null }) { Text("Apagar", color = Accent) } },
            dismissButton = { TextButton({ deleting = null }) { Text("Cancelar") } },
        )
    }
}

@OptIn(ExperimentalFoundationApi::class)
@Composable
private fun MovieCard(m: MovieItem, onClick: () -> Unit, onLong: () -> Unit) {
    val bmp = remember(m.thumb) { if (m.thumb.isNotEmpty()) BitmapFactory.decodeFile(m.thumb)?.asImageBitmap() else null }
    Column(Modifier.clip(RoundedCornerShape(20.dp)).background(Panel).combinedClickable(onClick = onClick, onLongClick = onLong).padding(10.dp)) {
        Box(Modifier.fillMaxWidth().aspectRatio(16f / 10f).clip(RoundedCornerShape(12.dp)).background(Color.White).border(1.dp, Line, RoundedCornerShape(12.dp)), Alignment.Center) {
            if (bmp != null) Image(bmp, null, Modifier.fillMaxSize(), contentScale = ContentScale.Fit)
        }
        Spacer(Modifier.height(8.dp))
        Text(m.name, color = Ink, fontWeight = FontWeight.SemiBold, maxLines = 1)
        Text("${m.w}×${m.h} · ${m.fps} fps · ${"%.1f".format(m.frames / m.fps.coerceAtLeast(1).toFloat())} s", color = Muted, fontSize = 12.sp)
    }
}

@Composable
private fun NewMovieDialog(onDismiss: () -> Unit, onCreate: (String, Int, Int, Int, Boolean) -> Unit) {
    val sizes = listOf(Triple("16:9  1920×1080", 1920, 1080), Triple("1:1  1080×1080", 1080, 1080), Triple("9:16  1080×1920", 1080, 1920), Triple("4:3  1600×1200", 1600, 1200))
    var name by remember { mutableStateOf("Untitled") }
    var size by remember { mutableIntStateOf(0) }
    var fps by remember { mutableIntStateOf(12) }
    var flip by remember { mutableStateOf(true) }
    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text("New Movie") },
        text = {
            Column(verticalArrangement = Arrangement.spacedBy(10.dp)) {
                OutlinedTextField(name, { name = it }, singleLine = true, label = { Text("Nome") })
                Row(Modifier.horizontalScroll(rememberScrollState()), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    sizes.forEachIndexed { i, s -> FilterChip(size == i, { size = i }, label = { Text(s.first) }) }
                }
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    listOf(8, 12, 24, 30).forEach { f -> FilterChip(fps == f, { fps = f }, label = { Text("$f fps") }) }
                }
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Text("Começar com um Flipbook", Modifier.weight(1f))
                    Switch(flip, { flip = it })
                }
            }
        },
        confirmButton = { TextButton({ onCreate(name.trim(), sizes[size].second, sizes[size].third, fps, flip) }) { Text("Criar", color = Accent) } },
        dismissButton = { TextButton(onDismiss) { Text("Cancelar") } },
    )
}
