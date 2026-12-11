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
import androidx.compose.foundation.verticalScroll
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
    val id: String, val name: String, val category: String,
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
            item.optBoolean("eraser"),
            List(p.length()) { j ->
                val param = p.getJSONObject(j)
                AnimBrushParam(
                    param.optString("key"), param.optString("label"),
                    param.optDouble("def").toFloat(), param.optDouble("min").toFloat(),
                    param.optDouble("max", 1.0).toFloat()
                )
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
    var settingsOpen by remember { mutableStateOf(false) }
    var settingsTab by remember { mutableIntStateOf(0) }
    var draftParams by remember { mutableStateOf<Map<String, Float>>(emptyMap()) }
    var size by remember { mutableFloatStateOf(draw.size) }
    var opacity by remember { mutableFloatStateOf(draw.opacity) }
    var hardness by remember { mutableFloatStateOf(draw.hardness) }
    var smoothing by remember { mutableFloatStateOf(draw.smoothing) }

    LaunchedEffect(Unit) {
        catalog = withContext(Dispatchers.Default) { readAnimBrushCatalog() }
    }

    val categories = remember(catalog) { listOf("Todos") + catalog.map { it.category }.distinct() }
    val filtered = remember(catalog, selectedCategory) {
        if (selectedCategory == "Todos") catalog else catalog.filter { it.category == selectedCategory }
    }
    val selected = catalog.firstOrNull { it.id == selectedBrushId }

    LaunchedEffect(draw.brushId, draw.brushParams, draw.size, draw.opacity, draw.hardness, draw.smoothing) {
        if (settingsOpen && draw.brushId == selectedBrushId) {
            selected?.let { brush ->
                draftParams = brush.params.associate { p -> p.key to (draw.brushParams[p.key] ?: p.def) }
            }
            size = draw.size
            opacity = draw.opacity
            hardness = draw.hardness
            smoothing = draw.smoothing
        }
    }

    fun selectBrush(brush: AnimBrushItem) {
        selectedBrushId = brush.id
        settingsTab = 0
        draftParams = brush.params.associate { p -> p.key to (draw.brushParams[p.key] ?: p.def) }
        Core.text("animBrushSelect", brush.id)
        settingsOpen = true
    }

    Dialog(onDismissRequest = onDismiss, properties = DialogProperties(usePlatformDefaultWidth = false)) {
        Surface(
            Modifier.fillMaxWidth(0.96f).fillMaxHeight(0.88f).widthIn(max = 560.dp),
            shape = RoundedCornerShape(22.dp), color = Panel, shadowElevation = 18.dp,
        ) {
            Column(Modifier.fillMaxSize().padding(12.dp), verticalArrangement = Arrangement.spacedBy(10.dp)) {
                Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
                    if (settingsOpen) IcBtn(Ic.Back, { settingsOpen = false }, box = 36.dp)
                    Column(Modifier.weight(1f)) {
                        Text(
                            if (settingsOpen) selected?.name ?: "Definições do pincel" else "Pincéis",
                            style = MaterialTheme.typography.titleMedium, color = Color.White
                        )
                        if (!settingsOpen) Text("${catalog.size} pincéis", style = MaterialTheme.typography.labelSmall, color = Muted)
                    }
                    IcBtn(Ic.Check, onDismiss, box = 36.dp, tint = Muted)
                }

                if (!settingsOpen) {
                    Row(
                        Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()),
                        horizontalArrangement = Arrangement.spacedBy(6.dp)
                    ) {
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
                    LazyColumn(Modifier.weight(1f).fillMaxWidth(), verticalArrangement = Arrangement.spacedBy(6.dp)) {
                        items(filtered, key = { it.id }) { brush ->
                            AnimBrushRow(brush, selectedBrushId == brush.id) { selectBrush(brush) }
                        }
                    }
                } else if (selected != null) {
                    AnimBrushLargePreview(selected.id)
                    Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                        FilterChip(selected = settingsTab == 0, onClick = { settingsTab = 0 }, label = { Text("Pincel") })
                        FilterChip(selected = settingsTab == 1, onClick = { settingsTab = 1 }, label = { Text("Pressão") })
                        FilterChip(selected = settingsTab == 2, onClick = { settingsTab = 2 }, label = { Text("Dinâmica") })
                    }

                    when (settingsTab) {
                        0 -> {
                            Column(
                                Modifier.weight(1f).fillMaxWidth().verticalScroll(rememberScrollState()),
                                verticalArrangement = Arrangement.spacedBy(8.dp)
                            ) {
                                BrushValueSlider("Tamanho", size, 1f..400f) {
                                    size = it
                                    Core.cmd("brushSize", it)
                                }
                                BrushValueSlider("Opacidade", opacity, 0.05f..1f) {
                                    opacity = it
                                    Core.cmd("brushOpacity", it)
                                }
                                BrushValueSlider("Dureza", hardness, 0f..1f) {
                                    hardness = it
                                    Core.cmd("brushHardness", it)
                                }
                                selected.params.forEach { param ->
                                    val value = (draftParams[param.key] ?: param.def).coerceIn(param.min, param.max)
                                    Column(verticalArrangement = Arrangement.spacedBy(2.dp)) {
                                        Row(verticalAlignment = Alignment.CenterVertically) {
                                            Text(param.label, color = Color.White, style = MaterialTheme.typography.labelSmall, modifier = Modifier.weight(1f))
                                            Text(String.format("%.2f", value), color = Muted, style = MaterialTheme.typography.labelSmall)
                                        }
                                        Slider(
                                            value = value,
                                            onValueChange = { draftParams = draftParams + (param.key to it) },
                                            valueRange = param.min..param.max,
                                            colors = SliderDefaults.colors(thumbColor = Accent, activeTrackColor = Accent)
                                        )
                                    }
                                }
                                BrushValueSlider("Smoothing (corda)", smoothing, 0f..1f) {
                                    smoothing = it
                                    Core.cmd("brushSmoothing", it)
                                }
                            }
                        }
                        1 -> BrushPressurePanel(draw, Modifier.weight(1f).fillMaxWidth())
                        else -> BrushDynamicsPanel(draw, Modifier.weight(1f).fillMaxWidth())
                    }

                    Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.End) {
                        Button(
                            onClick = {
                                selected.params.forEach { param ->
                                    draftParams[param.key]?.let { Core.text("animBrushParam", param.key, it) }
                                }
                                Core.cmd("brushSize", size)
                                Core.cmd("brushOpacity", opacity)
                                Core.cmd("brushHardness", hardness)
                                Core.cmd("brushSmoothing", smoothing)
                                onDismiss()
                            },
                            colors = ButtonDefaults.buttonColors(containerColor = Accent, contentColor = Color.White)
                        ) { Text("Aplicar") }
                    }
                } else {
                    Box(Modifier.weight(1f).fillMaxWidth(), contentAlignment = Alignment.Center) {
                        Text("A carregar pincéis…", color = Muted)
                    }
                }
            }
        }
    }
}

@Composable
private fun BrushValueSlider(label: String, value: Float, range: ClosedFloatingPointRange<Float>, onChange: (Float) -> Unit) {
    Column(verticalArrangement = Arrangement.spacedBy(2.dp)) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Text(label, color = Color.White, style = MaterialTheme.typography.labelSmall, modifier = Modifier.weight(1f))
            val displayValue = if (range.start >= 0f && range.endInclusive <= 1f) {
                "${(value * 100).toInt()}%"
            } else {
                String.format("%.0f", value)
            }
            Text(displayValue, color = Muted, style = MaterialTheme.typography.labelSmall)
        }
        Slider(
            value = value.coerceIn(range.start, range.endInclusive),
            onValueChange = onChange,
            valueRange = range,
            colors = SliderDefaults.colors(thumbColor = Accent, activeTrackColor = Accent)
        )
    }
}

@Composable
private fun BrushPressurePanel(draw: DrawS, modifier: Modifier = Modifier) {
    val sizeRule = draw.dynamics.getOrNull(0)?.sensors?.getOrNull(0) ?: BrushSensorCurveS()
    val opacityRule = draw.dynamics.getOrNull(1)?.sensors?.getOrNull(0) ?: BrushSensorCurveS()
    var sizeEnabled by remember(draw.brushId, sizeRule) { mutableStateOf(sizeRule.enabled && sizeRule.sensor == 0) }
    var opacityEnabled by remember(draw.brushId, opacityRule) { mutableStateOf(opacityRule.enabled && opacityRule.sensor == 0) }
    var sizeStrength by remember(draw.brushId, sizeRule) { mutableFloatStateOf(sizeRule.strength) }
    var opacityStrength by remember(draw.brushId, opacityRule) { mutableFloatStateOf(opacityRule.strength) }

    fun send(target: Int, enabled: Boolean, strength: Float, rule: BrushSensorCurveS) {
        val curve = (0..4).map { rule.curve.getOrElse(it) { it * 0.25f } }
        Core.cmd("brushDynamicSensor", target, 0, if (enabled) 1 else 0, 0, strength,
            curve[0], curve[1], curve[2], curve[3], curve[4])
    }

    Column(modifier.verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(12.dp)) {
        Text("Pressão da caneta", color = Color.White, style = MaterialTheme.typography.titleSmall)
        Text("A pressão pode alterar o tamanho e a opacidade do traço.", color = Muted, style = MaterialTheme.typography.bodySmall)
        Column(verticalArrangement = Arrangement.spacedBy(5.dp)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text("Pressão no tamanho", color = Color.White, modifier = Modifier.weight(1f))
                Switch(sizeEnabled, {
                    sizeEnabled = it
                    send(0, it, sizeStrength, sizeRule)
                })
            }
            Text("Influência ${(sizeStrength * 100).toInt()}%", color = Muted, style = MaterialTheme.typography.labelSmall)
            Slider(sizeStrength, {
                sizeStrength = it
                if (sizeEnabled) send(0, true, it, sizeRule)
            }, valueRange = 0f..1f, colors = SliderDefaults.colors(thumbColor = Accent, activeTrackColor = Accent))
        }
        Divider(color = Line)
        Column(verticalArrangement = Arrangement.spacedBy(5.dp)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text("Pressão na opacidade", color = Color.White, modifier = Modifier.weight(1f))
                Switch(opacityEnabled, {
                    opacityEnabled = it
                    send(1, it, opacityStrength, opacityRule)
                })
            }
            Text("Influência ${(opacityStrength * 100).toInt()}%", color = Muted, style = MaterialTheme.typography.labelSmall)
            Slider(opacityStrength, {
                opacityStrength = it
                if (opacityEnabled) send(1, true, it, opacityRule)
            }, valueRange = 0f..1f, colors = SliderDefaults.colors(thumbColor = Accent, activeTrackColor = Accent))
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
        Row(Modifier.padding(horizontal = 9.dp, vertical = 7.dp), verticalAlignment = Alignment.CenterVertically) {
            if (preview != null) Image(preview!!, null, Modifier.width(86.dp).height(34.dp), contentScale = ContentScale.Fit)
            Spacer(Modifier.width(9.dp))
            Text(brush.name, color = Color.White, style = MaterialTheme.typography.labelMedium, maxLines = 1)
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
