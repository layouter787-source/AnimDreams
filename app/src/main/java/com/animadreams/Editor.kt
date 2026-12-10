package com.animadreams

import android.content.Context
import android.graphics.Bitmap
import android.media.MediaMetadataRetriever
import android.media.MediaPlayer
import android.net.Uri
import android.os.Handler
import android.os.Looper
import android.widget.Toast
import androidx.activity.compose.BackHandler
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.*
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.gestures.detectVerticalDragGestures
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyRow
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.viewinterop.AndroidView
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.isActive
import kotlinx.coroutines.withContext
import java.io.File
import java.util.UUID
import kotlin.math.max
import kotlin.math.sqrt

@Composable
fun Editor(onExit: () -> Unit) {
    val context = LocalContext.current
    var pendingAudio by remember { mutableStateOf<Uri?>(null) }
    val audioPicker = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { pendingAudio = it }
    var ui by remember { mutableStateOf(Core.ui()) }
    var tr by remember { mutableStateOf(Transport()) }
    var selKey by remember { mutableStateOf<Pair<Int, Int>?>(null) }
    var selectedAudioId by remember { mutableIntStateOf(0) }
    var panelH by remember { mutableStateOf(320.dp) }
    LaunchedEffect(Unit) {
        while (true) {
            if (nativeVersion() != ui.version) ui = Core.ui()
            val t = nativeTransport()
            val n = Transport(t[0], t[1] == 1, t[2], t[3])
            if (n != tr) tr = n
            delay(30)
        }
    }
    LaunchedEffect(pendingAudio) {
        val uri = pendingAudio ?: return@LaunchedEffect
        pendingAudio = null
        try {
            val imported = withContext(Dispatchers.IO) {
                val audioDir = File(context.filesDir, "audio").apply { mkdirs() }
                val suffix = context.contentResolver.getType(uri)?.substringAfter('/')?.takeIf { it.matches(Regex("[A-Za-z0-9.+-]+")) } ?: "audio"
                val target = File(audioDir, "audio_${UUID.randomUUID()}.$suffix")
                context.contentResolver.openInputStream(uri)?.use { input ->
                    target.outputStream().use { output -> input.copyTo(output) }
                } ?: error("Não foi possível abrir o ficheiro de áudio.")
                val retriever = MediaMetadataRetriever()
                val durationMs = try {
                    retriever.setDataSource(target.absolutePath)
                    retriever.extractMetadata(MediaMetadataRetriever.METADATA_KEY_DURATION)?.toLongOrNull() ?: 3000L
                } finally { retriever.release() }
                target to durationMs
            }
            val durationFrames = max(1, (imported.second * ui.fps / 1000L).toInt())
            Core.text("audioAdd", imported.first.absolutePath, nativeTransport().getOrNull(0) ?: 0, durationFrames)
            Toast.makeText(context, "Áudio adicionado à timeline", Toast.LENGTH_SHORT).show()
        } catch (e: Exception) {
            Toast.makeText(context, "Falha ao importar áudio: ${e.message}", Toast.LENGTH_LONG).show()
        }
    }
    LaunchedEffect(tr.playing, ui.audioClips, ui.space) {
        if (!tr.playing || ui.space != 0 || ui.audioClips.isEmpty()) return@LaunchedEffect
        val players = withContext(Dispatchers.IO) {
            ui.audioClips.mapNotNull { clip ->
                runCatching {
                    MediaPlayer().apply {
                        setDataSource(clip.path)
                        setVolume(clip.gain, clip.gain)
                        prepare()
                    }
                }.getOrNull()?.let { clip to it }
            }
        }
        val started = mutableSetOf<Int>()
        try {
            while (isActive) {
                val frame = nativeTransport().getOrNull(0) ?: 0
                players.forEachIndexed { index, (clip, player) ->
                    if (frame < clip.start && index in started) {
                        runCatching { player.pause(); player.seekTo(0) }
                        started.remove(index)
                    }
                    if (frame >= clip.start && frame < clip.end && index !in started) {
                        runCatching { player.seekTo(((frame - clip.start) * 1000 / ui.fps).coerceAtLeast(0)); player.start() }
                        started.add(index)
                    }
                    if (frame >= clip.end && index in started) {
                        runCatching { player.pause() }
                        started.remove(index)
                    }
                }
                delay(20)
            }
        } finally {
            players.forEach { (_, player) -> runCatching { player.stop() }; player.release() }
        }
    }
    LaunchedEffect(ui.audioClips) {
        if (selectedAudioId != 0 && ui.audioClips.none { it.id == selectedAudioId }) selectedAudioId = 0
    }
    BackHandler { if (ui.space == 1) Core.cmd("exitDraw") else onExit() }
    Column(Modifier.fillMaxSize().background(Bg).systemBarsPadding()) {
        Box(Modifier.weight(1f).fillMaxWidth()) {
            AndroidView({ EngineSurface(it) }, Modifier.fillMaxSize())
            if (ui.space == 0) StageBar(ui, tr, onExit) else DrawOverlay(ui)
        }
        if (ui.space == 0) TimelinePanel(ui, tr, selKey, { selKey = it }, selectedAudioId, { selectedAudioId = it ?: 0 }, panelH, { panelH = it }, onAddAudio = { audioPicker.launch(arrayOf("audio/*")) })
        else FlipPanel(ui, tr)
    }
}

@Composable
private fun Pill(modifier: Modifier = Modifier, content: @Composable RowScope.() -> Unit) =
    Surface(modifier, shape = RoundedCornerShape(26.dp), color = Panel.copy(alpha = 0.94f), shadowElevation = 6.dp) {
        Row(Modifier.padding(horizontal = 4.dp), verticalAlignment = Alignment.CenterVertically, content = content)
    }

@Composable
private fun Chip(label: String, ic: Ic? = null, on: Boolean = false, enabled: Boolean = true, onClick: () -> Unit) {
    val tint = if (on) Color.White else Ink
    Row(
        Modifier.clip(RoundedCornerShape(18.dp)).background(if (on) Accent else Color(0xFFF0F1F5)).clickable(enabled = enabled, onClick = onClick)
            .padding(horizontal = 12.dp, vertical = 8.dp),
        verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp),
    ) {
        if (ic != null) Ico(ic, tint = if (enabled) tint else Muted, size = 16.dp)
        Text(label, color = if (enabled) tint else Muted, fontSize = 12.sp, fontWeight = FontWeight.SemiBold)
    }
}

private fun exportAsync(ctx: Context, kind: Int, name: String) {
    Thread {
        val dir = File(ctx.getExternalFilesDir(null), "exports/" + name.replace(Regex("[^A-Za-z0-9]"), "_")).also { it.mkdirs() }
        val ok = if (kind == 0) nativeExportPng(dir.absolutePath.toByteArray()) else nativeExportMp4(File(dir, "movie.mp4").absolutePath.toByteArray(), 8000)
        Handler(Looper.getMainLooper()).post { Toast.makeText(ctx, if (ok) "Exportado em ${dir.path}" else "Falha ao exportar", Toast.LENGTH_LONG).show() }
    }.start()
}

@Composable
private fun BoxScope.StageBar(ui: Ui, tr: Transport, onExit: () -> Unit) {
    val ctx = LocalContext.current
    var menu by remember { mutableStateOf(false) }
    Row(Modifier.align(Alignment.TopCenter).fillMaxWidth().padding(10.dp), verticalAlignment = Alignment.CenterVertically) {
        Pill {
            IcBtn(Ic.Back, onExit)
            Text(ui.name, color = Ink, fontWeight = FontWeight.SemiBold, modifier = Modifier.padding(end = 14.dp))
        }
        Chip("Desenhar", Ic.Brush, on = true) { Core.cmd("startDraw") }
        Spacer(Modifier.weight(1f))
        Pill {
            IcBtn(Ic.Undo, { Core.cmd("undo") }, enabled = ui.canUndo)
            IcBtn(Ic.Redo, { Core.cmd("redo") }, enabled = ui.canRedo)
            Box {
                IcBtn(Ic.Share, { menu = true })
                DropdownMenu(menu, { menu = false }) {
                    DropdownMenuItem({ Text("Salvar") }, { Core.cmd("save"); menu = false })
                    DropdownMenuItem({ Text("Exportar sequência PNG") }, { exportAsync(ctx, 0, ui.name); menu = false })
                    DropdownMenuItem({ Text("Exportar vídeo MP4") }, { exportAsync(ctx, 1, ui.name); menu = false })
                }
            }
        }
    }
    if (tr.export in 1..99) LinearProgressIndicator({ tr.export / 100f }, Modifier.align(Alignment.TopCenter).padding(top = 66.dp).width(200.dp), color = Accent)
}

@Composable
private fun TimelinePanel(ui: Ui, tr: Transport, selKey: Pair<Int, Int>?, onKey: (Pair<Int, Int>?) -> Unit, selectedAudioId: Int, onAudioSelect: (Int?) -> Unit, h: Dp, setH: (Dp) -> Unit, onAddAudio: () -> Unit) {
    var ppf by remember { mutableFloatStateOf(14f) }
    var lasso by remember { mutableStateOf(false) }
    var create by remember { mutableStateOf(false) }
    val hNow by rememberUpdatedState(h)
    val f = tr.playhead
    Surface(Modifier.fillMaxWidth().height(h), shape = RoundedCornerShape(topStart = 28.dp, topEnd = 28.dp), color = Panel, shadowElevation = 14.dp) {
        Column {
            Box(Modifier.fillMaxWidth().height(20.dp).pointerInput(Unit) { detectVerticalDragGestures { _, dy -> setH((hNow - dy.toDp()).coerceIn(200.dp, 560.dp)) } }, Alignment.Center) {
                Box(Modifier.width(44.dp).height(4.dp).clip(CircleShape).background(Line))
            }
            Row(Modifier.padding(horizontal = 12.dp), verticalAlignment = Alignment.CenterVertically) {
                Text("%02d:%02d.%02d".format(f / ui.fps / 60, f / ui.fps % 60, f % ui.fps), color = Ink, fontWeight = FontWeight.SemiBold, fontSize = 14.sp, modifier = Modifier.width(88.dp))
                Spacer(Modifier.weight(1f))
                IcBtn(Ic.Prev, { Core.cmd("seek", f - 1) })
                Box(Modifier.size(46.dp).clip(CircleShape).background(Accent).clickable { Core.cmd("play", if (tr.playing) 0 else 1) }, Alignment.Center) {
                    Ico(if (tr.playing) Ic.Pause else Ic.Play, tint = Color.White)
                }
                IcBtn(Ic.Next, { Core.cmd("seek", f + 1) })
                Spacer(Modifier.weight(1f))
                TextButton({ ppf = (ppf / 1.3f).coerceAtLeast(4f) }) { Text("−", color = Ink) }
                TextButton({ ppf = (ppf * 1.3f).coerceAtMost(60f) }) { Text("+", color = Ink) }
                IcBtn(Ic.Lasso, { lasso = !lasso }, tint = if (lasso) Accent else Ink)
                Box {
                    IcBtn(Ic.Plus, { create = true }, tint = Accent)
                    DropdownMenu(create, { create = false }) {
                        DropdownMenuItem({ Text("Flipbook") }, { Core.cmd("addFlipbook", 0, f, 0); create = false })
                        DropdownMenuItem({ Text("Drawing") }, { Core.cmd("addDrawing", 0, f, 0); create = false })
                        DropdownMenuItem({ Text("Track") }, { Core.cmd("addTrack"); create = false })
                        HorizontalDivider()
                        DropdownMenuItem({ Text("Importar áudio…") }, { onAddAudio(); create = false })
                    }
                }
            }
            Box(Modifier.weight(1f)) { Timeline(ui, tr, ppf, lasso, selKey, onKey, selectedAudioId, onAudioSelect) }
            ContextBar(ui, selKey, onKey, selectedAudioId, onAudioSelect)
            Box(Modifier.fillMaxWidth().padding(bottom = 10.dp), Alignment.Center) {
                Surface(shape = RoundedCornerShape(24.dp), color = Color(0xFFF0F1F5)) {
                    Row(Modifier.padding(4.dp)) {
                        listOf("Compose", "Perform", "Keyframe").forEachIndexed { i, t ->
                            val on = ui.mode == i
                            Box(Modifier.clip(RoundedCornerShape(20.dp)).background(if (on) Accent else Color.Transparent).clickable { Core.cmd("mode", i) }.padding(horizontal = 16.dp, vertical = 8.dp)) {
                                Text(t, color = if (on) Color.White else Ink, fontSize = 13.sp, fontWeight = FontWeight.SemiBold)
                            }
                        }
                    }
                }
            }
        }
    }
}

@Composable
private fun ContextBar(ui: Ui, selKey: Pair<Int, Int>?, onKey: (Pair<Int, Int>?) -> Unit, selectedAudioId: Int, onAudioSelect: (Int?) -> Unit) {
    val sel = ui.selected
    val audio = ui.audioClips.firstOrNull { it.id == selectedAudioId }
    val any = sel != null || ui.multi.isNotEmpty()
    val sliderColors = SliderDefaults.colors(thumbColor = Accent, activeTrackColor = Accent)
    Row(Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()).padding(horizontal = 10.dp, vertical = 4.dp), horizontalArrangement = Arrangement.spacedBy(8.dp), verticalAlignment = Alignment.CenterVertically) {
        if (audio != null) {
            Text(audio.name, color = Ink, fontSize = 12.sp, fontWeight = FontWeight.SemiBold, maxLines = 1)
            Text("Ganho", color = Muted, fontSize = 11.sp)
            Slider(audio.gain, { Core.cmd("audioGain", audio.id, it) }, Modifier.width(140.dp), valueRange = 0f..2f, colors = sliderColors)
            Chip("Apagar áudio", Ic.Trash) { Core.cmd("audioDelete", audio.id); onAudioSelect(null) }
            Chip("Fechar", onClick = { onAudioSelect(null) })
        } else when (ui.mode) {
            0 -> {
                if (sel?.type == 0) Chip("Edit", Ic.Pencil, on = true) { Core.cmd("enterDraw", sel.id) }
                Chip("Duplicate", Ic.Copy, enabled = sel != null) { Core.cmd("dupContent", sel?.id ?: 0) }
                Chip("Split", Ic.Split, enabled = sel != null) { Core.cmd("splitContent", sel?.id ?: 0) }
                Chip("Copy", Ic.Copy, enabled = any) { Core.cmd("copy") }
                Chip("Cut", Ic.Cut, enabled = any) { Core.cmd("cut") }
                Chip("Paste", Ic.Paste, enabled = ui.clip) { Core.cmd("paste", 0) }
                Chip("Delete", Ic.Trash, enabled = any) { Core.cmd("multiDelete") }
            }
            1 -> {
                Text("Motion filtering", color = Muted, fontSize = 12.sp)
                Slider(ui.motionFilter, { Core.cmd("motionFilter", it) }, Modifier.width(160.dp), colors = sliderColors)
                Text("Selecione um content e segure no palco para gravar.", color = Muted, fontSize = 12.sp)
            }
            else -> {
                listOf("Move & Scale" to 0, "Opacity" to 1, "HSB" to 3, "Blur" to 2).forEach { (n, k) -> Chip("+ $n", enabled = sel != null) { Core.cmd("keyAdd", k) } }
                if (selKey != null) {
                    val (kind, fr) = selKey
                    listOf("Linear", "Ease In", "Ease Out", "In-Out").forEachIndexed { i, n -> Chip(n) { Core.cmd("keyEase", kind, fr, i) } }
                    Chip("All", Ic.Check) { Core.cmd("keyEaseAll", kind, 3) }
                    Chip("Reverse") { Core.cmd("keyReverse", kind) }
                    Chip("Delete", Ic.Trash) { Core.cmd("keyDelete", kind, fr); onKey(null) }
                    val v = sel?.keys?.firstOrNull { it.kind == kind }?.keys?.firstOrNull { it.frame == fr }?.v
                    if (v != null) when (kind) {
                        1 -> Slider(v[0], { Core.cmd("keySet", 1, fr, it) }, Modifier.width(140.dp), valueRange = 0f..1f, colors = sliderColors)
                        2 -> Slider(v[0], { Core.cmd("keySet", 2, fr, it) }, Modifier.width(140.dp), valueRange = 0f..40f, colors = sliderColors)
                        3 -> {
                            Slider(v[0], { Core.cmd("keySet", 3, fr, it, v[1], v[2]) }, Modifier.width(110.dp), valueRange = -0.5f..0.5f, colors = sliderColors)
                            Slider(v[1], { Core.cmd("keySet", 3, fr, v[0], it, v[2]) }, Modifier.width(110.dp), valueRange = 0f..2f, colors = sliderColors)
                            Slider(v[2], { Core.cmd("keySet", 3, fr, v[0], v[1], it) }, Modifier.width(110.dp), valueRange = -1f..1f, colors = sliderColors)
                        }
                    }
                }
            }
        }
    }
}

// ---------------- Modo Desenho (Flipbook) ----------------
@Composable
private fun VSlider(value: Float, onChange: (Float) -> Unit) {
    Canvas(
        Modifier.width(40.dp).height(104.dp).clip(RoundedCornerShape(20.dp)).background(Color(0xFFEAECF1))
            .pointerInput(Unit) { detectVerticalDragGestures { ch, _ -> onChange(1f - (ch.position.y / size.height).coerceIn(0f, 1f)); ch.consume() } }
            .pointerInput(Unit) { detectTapGestures { onChange(1f - (it.y / size.height).coerceIn(0f, 1f)) } },
    ) {
        val th = 22.dp.toPx()
        drawRoundRect(Ink, Offset(4.dp.toPx(), 4.dp.toPx() + (1f - value) * (size.height - th - 8.dp.toPx())), Size(size.width - 8.dp.toPx(), th), CornerRadius(11.dp.toPx()))
    }
}

@Composable
private fun BoxScope.DrawOverlay(ui: Ui) {
    var colors by remember { mutableStateOf(false) }
    var brushLibrary by remember { mutableStateOf(false) }
    val d = ui.draw
    Row(Modifier.align(Alignment.TopCenter).fillMaxWidth().padding(10.dp), verticalAlignment = Alignment.CenterVertically) {
        Pill {
            IcBtn(Ic.Back, { Core.cmd("exitDraw") })
            Text("Flipbook", color = Ink, fontWeight = FontWeight.SemiBold, modifier = Modifier.padding(end = 12.dp))
        }
        Spacer(Modifier.weight(1f))
        Pill {
            Chip("Pincel", Ic.Brush, on = d.tool == 0) { Core.cmd("tool", 0) }
            Chip("Misturar", Ic.Smudge, on = d.tool == 1) { Core.cmd("tool", 1) }
            Chip("Borracha", Ic.Eraser, on = d.tool == 2) { Core.cmd("tool", 2) }
            Chip("Pincéis", Ic.Diamond, onClick = { brushLibrary = true })
            Row(
                Modifier.clip(RoundedCornerShape(18.dp)).background(Color(0xFFF0F1F5))
                    .clickable { colors = !colors }.padding(horizontal = 10.dp, vertical = 7.dp),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(6.dp),
            ) {
                Box(Modifier.size(18.dp).clip(CircleShape).background(Color(d.color)).border(1.dp, Line, CircleShape))
                Text("Cor", color = Ink, fontSize = 12.sp, fontWeight = FontWeight.SemiBold)
            }
        }
    }
    Surface(Modifier.align(Alignment.CenterStart).padding(start = 8.dp), shape = RoundedCornerShape(22.dp), color = Panel.copy(alpha = 0.96f), shadowElevation = 6.dp) {
        Column(Modifier.padding(horizontal = 8.dp, vertical = 10.dp), horizontalAlignment = Alignment.CenterHorizontally, verticalArrangement = Arrangement.spacedBy(5.dp)) {
            Text("TAMANHO", color = Muted, fontSize = 9.sp, fontWeight = FontWeight.Bold)
            VSlider(sqrt(((d.size - 2f) / 198f).coerceIn(0f, 1f))) { Core.cmd("brushSize", 2f + 198f * it * it) }
            Text("${d.size.toInt()} px", color = Ink, fontSize = 10.sp, fontWeight = FontWeight.SemiBold)
            HorizontalDivider(Modifier.width(34.dp), color = Line)
            Text("OPACIDADE", color = Muted, fontSize = 9.sp, fontWeight = FontWeight.Bold)
            VSlider(((d.opacity - 0.05f) / 0.95f).coerceIn(0f, 1f)) { Core.cmd("brushOpacity", 0.05f + 0.95f * it) }
            Text("${(d.opacity * 100).toInt()}%", color = Ink, fontSize = 10.sp, fontWeight = FontWeight.SemiBold)
            HorizontalDivider(Modifier.width(34.dp), color = Line)
            IcBtn(Ic.Undo, { Core.cmd("undo") }, enabled = ui.canUndo)
            IcBtn(Ic.Redo, { Core.cmd("redo") }, enabled = ui.canRedo)
        }
    }
    if (colors) ColorSheet(ui, Modifier.align(Alignment.TopEnd).padding(top = 68.dp, end = 10.dp))
    if (brushLibrary) BrushLibraryDialog(d) { brushLibrary = false }
}

@Composable
private fun ColorSheet(ui: Ui, modifier: Modifier) {
    val hsv = remember { FloatArray(3).also { android.graphics.Color.colorToHSV(ui.draw.color, it) } }
    var h by remember { mutableFloatStateOf(hsv[0]) }
    var s by remember { mutableFloatStateOf(hsv[1]) }
    var v by remember { mutableFloatStateOf(hsv[2]) }
    fun push() = Core.cmd("color", android.graphics.Color.HSVToColor(floatArrayOf(h, s, v)).toLong() and 0xFFFFFFFFL)
    val sc = SliderDefaults.colors(thumbColor = Accent, activeTrackColor = Accent)
    Surface(modifier.width(250.dp), shape = RoundedCornerShape(22.dp), color = Panel, shadowElevation = 10.dp) {
        Column(Modifier.padding(14.dp)) {
            Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                listOf(0xFF14151A, 0xFFFFFFFF, 0xFFFF3B6B, 0xFFFF9F43, 0xFFFFD166, 0xFF4CD9A0, 0xFF4CC9F0, 0xFF7C6CFF).forEach { c ->
                    Box(Modifier.size(24.dp).clip(CircleShape).background(Color(c)).border(1.dp, Line, CircleShape).clickable {
                        android.graphics.Color.colorToHSV(c.toInt(), hsv); h = hsv[0]; s = hsv[1]; v = hsv[2]; push()
                    })
                }
            }
            Text("Matiz", color = Muted, fontSize = 11.sp)
            Slider(h, { h = it; push() }, valueRange = 0f..360f, colors = sc)
            Text("Saturação", color = Muted, fontSize = 11.sp)
            Slider(s, { s = it; push() }, colors = sc)
            Text("Brilho", color = Muted, fontSize = 11.sp)
            Slider(v, { v = it; push() }, colors = sc)
            Text("Dureza", color = Muted, fontSize = 11.sp)
            Slider(ui.draw.hardness, { Core.cmd("brushHardness", it) }, colors = sc)
        }
    }
}

private fun thumbBitmap(art: Int): ImageBitmap? {
    val a = nativeThumb(art, 64) ?: return null
    val w = a[0]
    return Bitmap.createBitmap(a, 1, w, w, (a.size - 1) / w, Bitmap.Config.ARGB_8888).asImageBitmap()
}

@Composable
private fun FlipPanel(ui: Ui, tr: Transport) {
    val c = ui.drawing
    if (c == null) {
        Surface(Modifier.fillMaxWidth(), shape = RoundedCornerShape(topStart = 28.dp, topEnd = 28.dp), color = Panel) {
            Row(Modifier.fillMaxWidth().padding(16.dp), verticalAlignment = Alignment.CenterVertically) {
                Text("Este projeto ainda não tem um flipbook.", color = Ink, fontWeight = FontWeight.SemiBold)
                Spacer(Modifier.weight(1f))
                Button(onClick = { Core.cmd("startDraw") }) { Text("Criar flipbook") }
            }
        }
        return
    }
    var menu by remember { mutableStateOf(false) }
    var frameMenuAt by remember { mutableIntStateOf(-1) }
    var frameMenuTrack by remember { mutableIntStateOf(-1) }
    val trackStates = remember(c.id, c.ftracks.size) { List(c.ftracks.size) { androidx.compose.foundation.lazy.LazyListState() } }
    LaunchedEffect(tr.drawLocal, ui.draw.ft) {
        trackStates.getOrNull(ui.draw.ft)?.animateScrollToItem(max(0, tr.drawLocal - 3))
    }
    val cur = c.ftracks.getOrNull(ui.draw.ft)?.frames?.firstOrNull { tr.drawLocal >= it.start && tr.drawLocal < it.start + it.dur }
    Surface(Modifier.fillMaxWidth(), shape = RoundedCornerShape(topStart = 28.dp, topEnd = 28.dp), color = Panel, shadowElevation = 14.dp) {
        Column(Modifier.padding(horizontal = 12.dp, vertical = 8.dp)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                TextButton({ Core.cmd("play", if (tr.playing) 0 else 1) }) { Text(if (tr.playing) "Pause" else "Play", color = Ink, fontWeight = FontWeight.Bold) }
                IcBtn(Ic.Prev, { Core.cmd("seek", tr.drawLocal - 1) })
                IcBtn(Ic.Next, { Core.cmd("seek", tr.drawLocal + 1) })
                Text("${tr.drawLocal + 1}/${c.dur}", color = Muted, fontSize = 12.sp)
                Spacer(Modifier.weight(1f))
                IcBtn(Ic.Onion, { Core.cmd("onion", if (ui.draw.onionOn) 0 else 1, 1, 1) }, tint = if (ui.draw.onionOn) Accent else Ink)
                Box {
                    IcBtn(Ic.Layers, { menu = true })
                    DropdownMenu(menu, { menu = false }) {
                        listOf(
                            "Duplicar frame" to { Core.cmd("dupFrame") }, "Apagar frame" to { Core.cmd("delFrame") },
                            "Limpar frame" to { Core.cmd("clearFrame") }, "Dividir frame" to { Core.cmd("splitFrame") },
                            "Preencher duração" to { Core.cmd("fillDur") }, "Hold +1" to { Core.cmd("setDur", (cur?.dur ?: 1) + 1) },
                            "Hold −1" to { Core.cmd("setDur", max(1, (cur?.dur ?: 2) - 1)) }, "Inverter frames" to { Core.cmd("flipFrames", 0, c.dur) },
                            "Nova faixa" to { Core.cmd("addFlipTrack") }, "Apagar faixa" to { Core.cmd("ftDelete", ui.draw.ft) },
                            "Opacidade da faixa 100%" to { Core.cmd("ftOpacity", ui.draw.ft, 1f) }, "Opacidade da faixa 50%" to { Core.cmd("ftOpacity", ui.draw.ft, 0.5f) },
                        ).forEach { (t, a) -> DropdownMenuItem({ Text(t) }, { a(); menu = false }) }
                    }
                }
                IcBtn(Ic.Plus, { Core.cmd("addFrame") }, tint = Accent)
            }
            Column(Modifier.heightIn(max = 170.dp).verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(6.dp)) {
                c.ftracks.withIndex().reversed().forEach { (i, ft) ->
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        val col = TrackColors[i % TrackColors.size]
                        Row(
                            Modifier.width(96.dp).clip(RoundedCornerShape(16.dp)).background(if (ft.visible) col else Color(0xFFF0F1F5))
                                .clickable { Core.cmd("drawFt", i) }.padding(horizontal = 8.dp, vertical = 8.dp),
                            verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp),
                        ) {
                            Box(Modifier.size(16.dp).clip(RoundedCornerShape(4.dp)).background(Color.White).border(1.dp, Line, RoundedCornerShape(4.dp)).clickable { Core.cmd("ftVisible", i, if (ft.visible) 0 else 1) }, Alignment.Center) {
                                if (ft.visible) Ico(Ic.Check, tint = Ink, size = 12.dp)
                            }
                            Text(ft.name, color = if (ft.visible) Color.White else Muted, fontSize = 11.sp, maxLines = 1)
                        }
                        Spacer(Modifier.width(8.dp))
                        LazyRow(state = trackStates[i], horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                            items(c.dur) { local ->
                                val fr = ft.frames.firstOrNull { local >= it.start && local < it.start + it.dur }
                                val selected = i == ui.draw.ft && local == tr.drawLocal
                                Box(
                                    Modifier.size(44.dp, 40.dp).clip(RoundedCornerShape(8.dp)).background(if (fr != null) Color.White else Color(0xFFEDEFF4))
                                        .border(if (selected) 2.dp else 1.dp, if (selected) Accent else Line, RoundedCornerShape(8.dp))
                                        .clickable {
                                            if (selected) {
                                                frameMenuAt = local
                                                frameMenuTrack = i
                                            } else {
                                                Core.cmd("drawFt", i)
                                                Core.cmd("seek", local)
                                            }
                                        },
                                    Alignment.Center,
                                ) {
                                    if (fr != null && fr.art != 0) {
                                        val bmp = remember(fr.art, fr.ver) { thumbBitmap(fr.art) }
                                        if (bmp != null) Image(bmp, null, Modifier.fillMaxSize().padding(2.dp), contentScale = ContentScale.Fit, alpha = if (local == fr.start) 1f else 0.35f)
                                    }
                                    DropdownMenu(
                                        expanded = frameMenuAt == local && frameMenuTrack == i,
                                        onDismissRequest = { frameMenuAt = -1; frameMenuTrack = -1 },
                                    ) {
                                        DropdownMenuItem({ Text("Apagar frame") }, { Core.cmd("delFrame"); frameMenuAt = -1; frameMenuTrack = -1 })
                                        DropdownMenuItem({ Text("Copiar") }, { Core.cmd("copyFrame"); frameMenuAt = -1; frameMenuTrack = -1 })
                                        DropdownMenuItem({ Text("Duplicar") }, { Core.cmd("dupFrame"); frameMenuAt = -1; frameMenuTrack = -1 })
                                        HorizontalDivider()
                                        DropdownMenuItem({ Text("Colar à esquerda") }, { Core.cmd("pasteFrameLeft"); frameMenuAt = -1; frameMenuTrack = -1 })
                                        DropdownMenuItem({ Text("Colar à direita") }, { Core.cmd("pasteFrameRight"); frameMenuAt = -1; frameMenuTrack = -1 })
                                        HorizontalDivider()
                                        DropdownMenuItem({ Text("Novo frame à esquerda") }, { Core.cmd("addFrameLeft"); frameMenuAt = -1; frameMenuTrack = -1 })
                                        DropdownMenuItem({ Text("Novo frame à direita") }, { Core.cmd("addFrameRight"); frameMenuAt = -1; frameMenuTrack = -1 })
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
