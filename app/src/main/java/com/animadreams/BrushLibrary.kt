package com.animadreams

import android.graphics.Bitmap
import org.json.JSONObject
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.Image
import androidx.compose.foundation.clickable
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.rememberScrollState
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
import androidx.compose.ui.window.Dialog
import androidx.compose.ui.window.DialogProperties
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import org.json.JSONArray

private data class AnimBrushParam(val key: String, val label: String, val def: Float, val min: Float, val max: Float)
private data class AnimBrushItem(
    val id: String, val name: String, val category: String, val description: String,
    val eraser: Boolean, val params: List<AnimBrushParam>
)

private fun readAnimBrushCatalog(): List<AnimBrushItem> {
    val root = JSONObject(String(nativeBrushCatalog(), Charsets.UTF_8))
    val array = root.optJSONArray("brushes") ?: JSONArray()
    return List(array.length()) { i ->
        val item = array.getJSONObject(i)
        val p = item.optJSONArray("params") ?: JSONArray()
        AnimBrushItem(
            item.optString("id"), item.optString("name"), item.optString("category"),
            item.optString("description"), item.optBoolean("eraser"),
            List(p.length()) { j ->
                val param = p.getJSONObject(j)
                AnimBrushParam(param.optString("key"), param.optString("label"),
                    param.optDouble("def").toFloat(), param.optDouble("min").toFloat(),
                    param.optDouble("max", 1.0).toFloat())
            }
        )
    }
}

private suspend fun loadAnimBrushPreview(id: String): ImageBitmap? = withContext(Dispatchers.Default) {
    val data = nativeBrushPreviewById(id.toByteArray(Charsets.UTF_8)) ?: return@withContext null
    if (data.size < 2) return@withContext null
    val width = data[0]
    val pixels = data.copyOfRange(1, data.size)
    if (width <= 0 || pixels.isEmpty() || pixels.size % width != 0) return@withContext null
    Bitmap.createBitmap(pixels, width, pixels.size / width, Bitmap.Config.ARGB_8888).asImageBitmap()
}

@Composable
fun BrushLibraryDialog(draw: DrawS, onDismiss: () -> Unit) {
    var catalog by remember { mutableStateOf<List<AnimBrushItem>>(emptyList()) }
    var selectedCategory by remember { mutableStateOf("Todos") }
    var selectedBrushId by remember(draw.brushId) { mutableStateOf(draw.brushId) }
    var showDynamics by remember { mutableStateOf(false) }
    LaunchedEffect(Unit) {
        catalog = withContext(Dispatchers.Default) { readAnimBrushCatalog() }
        if (selectedBrushId.isBlank()) selectedBrushId = catalog.firstOrNull { !it.eraser }?.id.orEmpty()
    }
    val categories = remember(catalog) { listOf("Todos") + catalog.map { it.category }.distinct() }
    val filtered = remember(catalog, selectedCategory) {
        if (selectedCategory == "Todos") catalog else catalog.filter { it.category == selectedCategory }
    }
    val selected = catalog.firstOrNull { it.id == selectedBrushId }

    Dialog(onDismissRequest = onDismiss, properties = DialogProperties(usePlatformDefaultWidth = false)) {
        Surface(
            Modifier.fillMaxWidth(0.96f).fillMaxHeight(0.88f).widthIn(max = 560.dp),
            shape = RoundedCornerShape(22.dp), color = Panel, shadowElevation = 18.dp,
        ) {
            Column(Modifier.fillMaxSize().padding(12.dp), verticalArrangement = Arrangement.spacedBy(9.dp)) {
                Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
                    Column(Modifier.weight(1f)) {
                        Text("Biblioteca de pincéis", style = MaterialTheme.typography.titleMedium, color = Color.White)
                        Text("${catalog.size} pincéis", style = MaterialTheme.typography.labelSmall, color = Muted)
                    }
                    IcBtn(Ic.Check, onDismiss, box = 34.dp, tint = Muted)
                }
                Row(Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                    categories.forEach { category ->
                        FilterChip(
                            selected = selectedCategory == category,
                            onClick = { selectedCategory = category },
                            label = { Text(category.replaceFirstChar { it.uppercase() }) },
                            colors = FilterChipDefaults.filterChipColors(
                                selectedContainerColor = Accent.copy(alpha = 0.18f),
                                selectedLabelColor = Color.White,
                                labelColor = Muted
                            )
                        )
                    }
                }
                Row(Modifier.weight(1f).fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                    LazyColumn(Modifier.weight(1.15f), verticalArrangement = Arrangement.spacedBy(5.dp)) {
                        items(filtered, key = { it.id }) { brush ->
                            AnimBrushRow(brush, selectedBrushId == brush.id) {
                                selectedBrushId = brush.id
                                Core.text("animBrushSelect", brush.id)
                            }
                        }
                    }
                    Column(Modifier.weight(0.95f).fillMaxHeight(), verticalArrangement = Arrangement.spacedBy(7.dp)) {
                        if (selected != null) {
                            Text(selected.name, color = Color.White, style = MaterialTheme.typography.titleSmall)
                            Text(selected.description, color = Muted, style = MaterialTheme.typography.bodySmall)
                            AnimBrushLargePreview(selected.id)
                            Row(horizontalArrangement = Arrangement.spacedBy(5.dp)) {
                                FilterChip(selected = !showDynamics, onClick = { showDynamics = false }, label = { Text("Pincel") })
                                FilterChip(selected = showDynamics, onClick = { showDynamics = true }, label = { Text("Dinâmica") })
                            }
                            if (showDynamics) {
                                BrushDynamicsPanel(draw, Modifier.weight(1f).fillMaxWidth())
                            } else {
                                Text("Configurações", color = Color.White, style = MaterialTheme.typography.labelLarge)
                                LazyColumn(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                                    items(selected.params, key = { it.key }) { param ->
                                        var value by remember(selected.id, param.key, draw.brushParams[param.key]) { mutableFloatStateOf(draw.brushParams[param.key] ?: param.def) }
                                        Column(verticalArrangement = Arrangement.spacedBy(2.dp)) {
                                            Row(verticalAlignment = Alignment.CenterVertically) {
                                                Text(param.label, color = Color.White, style = MaterialTheme.typography.labelSmall, modifier = Modifier.weight(1f))
                                                Text(String.format("%.2f", value), color = Muted, style = MaterialTheme.typography.labelSmall)
                                            }
                                            Slider(
                                                value = value.coerceIn(param.min, param.max),
                                                onValueChange = {
                                                    value = it
                                                    Core.text("animBrushParam", param.key, it)
                                                },
                                                valueRange = param.min..param.max,
                                                colors = SliderDefaults.colors(thumbColor = Accent, activeTrackColor = Accent)
                                            )
                                        }
                                    }
                                }
                            }
                        } else {
                            Text("A carregar biblioteca…", color = Muted)
                        }
                    }
                }
                Divider(color = Line)
                Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    Text("Smoothing (corda)", color = Color.White, style = MaterialTheme.typography.labelMedium)
                    Slider(
                        value = draw.smoothing.coerceIn(0f, 1f),
                        onValueChange = { Core.cmd("brushSmoothing", it) },
                        modifier = Modifier.weight(1f),
                        valueRange = 0f..1f,
                        colors = SliderDefaults.colors(thumbColor = Accent, activeTrackColor = Accent)
                    )
                    Text("${(draw.smoothing * 100).toInt()}%", color = Muted, style = MaterialTheme.typography.labelSmall)
                }
            }
        }
    }
}

@Composable
private fun AnimBrushRow(brush: AnimBrushItem, selected: Boolean, onClick: () -> Unit) {
    var preview by remember(brush.id) { mutableStateOf<ImageBitmap?>(null) }
    LaunchedEffect(brush.id) { preview = loadAnimBrushPreview(brush.id) }
    Surface(
        Modifier.fillMaxWidth().clickable(onClick = onClick),
        shape = RoundedCornerShape(9.dp),
        color = if (selected) Accent.copy(alpha = 0.16f) else Color(0xFF292B30),
        border = BorderStroke(if (selected) 1.5.dp else 0.5.dp, if (selected) Accent else Line)
    ) {
        Row(Modifier.padding(horizontal = 7.dp, vertical = 5.dp), verticalAlignment = Alignment.CenterVertically) {
            if (preview != null) Image(preview!!, null, Modifier.width(64.dp).height(27.dp), contentScale = ContentScale.Fit)
            Spacer(Modifier.width(7.dp))
            Text(brush.name, color = Color.White, style = MaterialTheme.typography.labelSmall, maxLines = 2)
        }
    }
}

@Composable
private fun AnimBrushLargePreview(id: String) {
    var preview by remember(id) { mutableStateOf<ImageBitmap?>(null) }
    LaunchedEffect(id) { preview = loadAnimBrushPreview(id) }
    Surface(Modifier.fillMaxWidth().height(76.dp), color = Color(0xFF202126), shape = RoundedCornerShape(10.dp)) {
        if (preview != null) Image(preview!!, null, Modifier.fillMaxSize().padding(5.dp), contentScale = ContentScale.Fit)
    }
}
