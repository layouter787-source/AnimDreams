package com.animadreams

import android.util.Log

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
fun Theater(onOpen: (String) -> Unit, onCreated: (String) -> Unit) {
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
        NewMovieDialog(onDismiss = { creating = false }) { name, w, h, fps ->
            creating = false
            Log.i("AMATCH_DIAG", "CREATE: before nativeCreateMovie ${w}x${h} @${fps}fps")
            val bytes = nativeCreateMovie(name.toByteArray(Charsets.UTF_8), w, h, fps, true)
            Log.i("AMATCH_DIAG", "CREATE: nativeCreateMovie returned ${bytes.size} bytes")
            val path = String(bytes, Charsets.UTF_8)
            if (path.isNotEmpty()) {
                Log.i("AMATCH_DIAG", "CREATE: path received; entering editor")
                onCreated(path)
            } else {
                Log.e("AMATCH_DIAG", "CREATE: native engine returned an empty path")
            }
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
private fun NewMovieDialog(onDismiss: () -> Unit, onCreate: (String, Int, Int, Int) -> Unit) {
    val presets = listOf(
        Triple("16:9", 1920, 1080),
        Triple("9:16", 1080, 1920),
        Triple("1:1", 1080, 1080),
        Triple("4:3", 1600, 1200),
    )
    var name by remember { mutableStateOf("Untitled") }
    var selected by remember { mutableIntStateOf(0) }
    var custom by remember { mutableStateOf(false) }
    var widthText by remember { mutableStateOf("1920") }
    var heightText by remember { mutableStateOf("1080") }
    var fps by remember { mutableIntStateOf(12) }
    val width = if (custom) widthText.toIntOrNull() else presets[selected].second
    val height = if (custom) heightText.toIntOrNull() else presets[selected].third
    val validSize = width != null && height != null && width in 64..4096 && height in 64..4096
    val validName = name.trim().isNotEmpty()

    androidx.compose.ui.window.Dialog(onDismissRequest = onDismiss, properties = androidx.compose.ui.window.DialogProperties(usePlatformDefaultWidth = false)) {
        Surface(
            modifier = Modifier.fillMaxWidth(0.94f).widthIn(max = 560.dp).heightIn(max = 760.dp),
            shape = RoundedCornerShape(28.dp),
            color = Panel,
            shadowElevation = 20.dp,
        ) {
            Column(
                Modifier.fillMaxWidth().verticalScroll(rememberScrollState()).padding(22.dp),
                verticalArrangement = Arrangement.spacedBy(18.dp),
            ) {
                Column(verticalArrangement = Arrangement.spacedBy(4.dp)) {
                    Text("Novo projeto", color = Ink, fontSize = 25.sp, fontWeight = FontWeight.Bold)
                    Text("Configure o palco e a taxa de animação.", color = Muted, fontSize = 13.sp)
                }

                Column(verticalArrangement = Arrangement.spacedBy(7.dp)) {
                    Text("NOME DO PROJETO", color = Muted, fontSize = 11.sp, fontWeight = FontWeight.Bold)
                    OutlinedTextField(
                        value = name,
                        onValueChange = { name = it },
                        modifier = Modifier.fillMaxWidth(),
                        singleLine = true,
                        placeholder = { Text("Ex.: Minha animação") },
                        shape = RoundedCornerShape(14.dp),
                    )
                }

                Column(verticalArrangement = Arrangement.spacedBy(10.dp)) {
                    Text("PROPORÇÃO DO PALCO", color = Muted, fontSize = 11.sp, fontWeight = FontWeight.Bold)
                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        presets.take(2).forEachIndexed { i, p ->
                            FilterChip(
                                selected = !custom && selected == i,
                                onClick = { selected = i; custom = false },
                                label = { Text("${p.first}  ${p.second}×${p.third}") },
                                modifier = Modifier.weight(1f),
                            )
                        }
                    }
                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        presets.drop(2).forEachIndexed { i, p ->
                            val index = i + 2
                            FilterChip(
                                selected = !custom && selected == index,
                                onClick = { selected = index; custom = false },
                                label = { Text("${p.first}  ${p.second}×${p.third}") },
                                modifier = Modifier.weight(1f),
                            )
                        }
                    }
                    FilterChip(
                        selected = custom,
                        onClick = { custom = true },
                        label = { Text("Dimensões personalizadas") },
                    )
                    if (custom) {
                        Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                            OutlinedTextField(
                                value = widthText, onValueChange = { widthText = it.filter(Char::isDigit) },
                                modifier = Modifier.weight(1f), singleLine = true, label = { Text("Largura") },
                            )
                            OutlinedTextField(
                                value = heightText, onValueChange = { heightText = it.filter(Char::isDigit) },
                                modifier = Modifier.weight(1f), singleLine = true, label = { Text("Altura") },
                            )
                        }
                        Text("Cada dimensão deve ficar entre 64 e 4096 px.", color = if (validSize) Muted else Accent, fontSize = 11.sp)
                    }
                }

                Column(verticalArrangement = Arrangement.spacedBy(10.dp)) {
                    Text("VELOCIDADE DA ANIMAÇÃO", color = Muted, fontSize = 11.sp, fontWeight = FontWeight.Bold)
                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        listOf(8, 12, 24, 30).forEach { value ->
                            FilterChip(
                                selected = fps == value,
                                onClick = { fps = value },
                                label = { Text("$value fps") },
                                modifier = Modifier.weight(1f),
                            )
                        }
                    }
                    Text("Pode alterar a duração e adicionar frames depois, dentro do editor.", color = Muted, fontSize = 12.sp)
                }

                Surface(color = Bg, shape = RoundedCornerShape(14.dp)) {
                    Row(Modifier.fillMaxWidth().padding(13.dp), verticalAlignment = Alignment.CenterVertically) {
                        Box(Modifier.size(42.dp, 30.dp).clip(RoundedCornerShape(5.dp)).background(Color.White).border(1.dp, Line, RoundedCornerShape(5.dp)))
                        Spacer(Modifier.width(12.dp))
                        Column(Modifier.weight(1f)) {
                            Text(if (validSize) "$width × $height px" else "Dimensões inválidas", color = Ink, fontWeight = FontWeight.SemiBold, fontSize = 13.sp)
                            Text("$fps quadros por segundo · projeto vazio", color = Muted, fontSize = 11.sp)
                        }
                    }
                }

                Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.End, verticalAlignment = Alignment.CenterVertically) {
                    TextButton(onClick = onDismiss) { Text("Cancelar", color = Muted) }
                    Spacer(Modifier.width(8.dp))
                    Button(
                        onClick = { if (validName && validSize) onCreate(name.trim(), width!!, height!!, fps) },
                        enabled = validName && validSize,
                        colors = ButtonDefaults.buttonColors(containerColor = Accent),
                        shape = RoundedCornerShape(14.dp),
                    ) { Text("Criar projeto") }
                }
            }
        }
    }
}
