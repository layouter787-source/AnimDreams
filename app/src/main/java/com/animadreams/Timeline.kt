package com.animadreams

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.gestures.drag
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.runtime.*
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clipToBounds
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.input.pointer.positionChange
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.drawText
import androidx.compose.ui.text.rememberTextMeasurer
import androidx.compose.ui.unit.sp
import kotlin.math.floor
import kotlin.math.max
import kotlin.math.roundToInt

private class TRow(val track: TrackS, val index: Int, val y: Float, val lanes: List<KeyTrackS>)
private class Hit(val c: ContentS, val mode: Int, val row: TRow)
private class DragS(val id: Int, val mode: Int, val dF: Int, val row: Int)
private class AudioDragS(val id: Int, val dF: Int)

private val KeyNames = listOf("Move & Scale", "Opacity", "Gaussian Blur", "HSB")

// Timeline: régua, tracks com contents, lanes de keyframes (modo Keyframe), playhead e laço.
// A UI só desenha e envia gestos como comandos; quem decide é o núcleo C++.
@Composable
fun Timeline(
    ui: Ui, tr: Transport, ppfDp: Float, lassoOn: Boolean, selKey: Pair<Int, Int>?,
    onKey: (Pair<Int, Int>?) -> Unit,
    selectedAudioId: Int = 0, onAudioSelect: (Int?) -> Unit = {}, modifier: Modifier = Modifier,
) {
    val d = LocalDensity.current.density
    val ppf = ppfDp * d
    val rulerH = 28f * d
    val rowH = 54f * d
    val laneH = 26f * d
    var scrollX by remember { mutableFloatStateOf(0f) }
    var scrollY by remember { mutableFloatStateOf(0f) }
    var dst by remember { mutableStateOf<DragS?>(null) }
    var audioDst by remember { mutableStateOf<AudioDragS?>(null) }
    var lasso by remember { mutableStateOf<List<Offset>>(emptyList()) }
    val tm = rememberTextMeasurer()
    fun seekTimelineFrame(frame: Int) {
        Core.cmd("seek", if (ui.space == 1) frame - (ui.drawing?.start ?: 0) else frame)
    }
    val rows = remember(ui) {
        var y = 0f
        ui.tracks.mapIndexed { i, t ->
            val lanes = if (ui.mode == 2) (t.contents.firstOrNull { it.id == ui.sel }?.keys ?: emptyList()) else emptyList()
            TRow(t, i, y, lanes).also { y += rowH + lanes.size * laneH }
        }
    }
    val selC = ui.selected

    fun frameAt(x: Float) = max(0, floor((x + scrollX) / ppf).toInt())
    fun rowTop(r: TRow) = rulerH + r.y - scrollY
    fun rowAt(y: Float) = rows.firstOrNull { y >= rowTop(it) && y < rowTop(it) + rowH }
    val contentBottom = rows.lastOrNull()?.let { it.y + rowH + it.lanes.size * laneH } ?: 0f
    fun audioTop() = rulerH + contentBottom - scrollY
    fun audioHit(p: Offset): AudioClipS? {
        if (p.y < audioTop() || p.y > audioTop() + 44f * d) return null
        return ui.audioClips.firstOrNull { clip ->
            val x0 = clip.start * ppf - scrollX
            val x1 = clip.end * ppf - scrollX
            p.x in x0..x1
        }
    }

    fun hit(p: Offset): Hit? {
        val r = rowAt(p.y) ?: return null
        for (c in r.track.contents) {
            val x0 = c.start * ppf - scrollX
            val x1 = c.end * ppf - scrollX
            if (p.x in x0..x1) {
                val edge = 18f * d
                val mode = if (c.id != ui.sel) 0 else if (p.x - x0 < edge) 1 else if (x1 - p.x < edge) 2 else 0
                return Hit(c, mode, r)
            }
        }
        return null
    }

    fun keyAt(p: Offset): Pair<Int, Int>? {
        val c = selC ?: return null
        for (r in rows) for ((li, kt) in r.lanes.withIndex()) {
            val cy = rowTop(r) + rowH + li * laneH + laneH / 2
            if (kotlin.math.abs(p.y - cy) > laneH / 2) continue
            for (k in kt.keys) if (kotlin.math.abs(p.x - ((c.start + k.frame) * ppf - scrollX)) < 14f * d) return kt.kind to k.frame
        }
        return null
    }

    Canvas(
        modifier.fillMaxSize().clipToBounds().pointerInput(ui, lassoOn, ppfDp) {
            awaitEachGesture {
                val down = awaitFirstDown(requireUnconsumed = false)
                val start = down.position
                val inRuler = start.y < rulerH
                val h = if (inRuler || lassoOn) null else hit(start)
                val kh = if (inRuler || lassoOn) null else keyAt(start)
                val ah = if (inRuler || lassoOn) null else audioHit(start)
                var moved = false
                var acc = Offset.Zero
                if (inRuler) seekTimelineFrame(frameAt(start.x))
                if (lassoOn && !inRuler) lasso = listOf(start)
                drag(down.id) { ch ->
                    val dp = ch.positionChange()
                    acc += dp
                    ch.consume()
                    if (acc.getDistance() > 8f * d) moved = true
                    when {
                        inRuler -> { onAudioSelect(null); seekTimelineFrame(frameAt(ch.position.x)) }
                        lassoOn -> lasso = lasso + ch.position
                        ah != null && moved -> audioDst = AudioDragS(ah.id, (acc.x / ppf).roundToInt())
                        h != null && moved -> dst = DragS(h.c.id, h.mode, (acc.x / ppf).roundToInt(), rowAt(ch.position.y)?.index ?: h.row.index)
                        moved -> { scrollX = max(0f, scrollX - dp.x); scrollY = max(0f, scrollY - dp.y) }
                    }
                }
                val dg = dst
                val ad = audioDst
                if (lassoOn && lasso.size > 2) {
                    val pts = lasso.flatMap { p ->
                        val r = rows.lastOrNull { rowTop(it) <= p.y } ?: rows.first()
                        listOf(((p.x + scrollX) / ppf).toDouble(), r.index + ((p.y - rowTop(r)) / rowH).coerceIn(0f, 1f).toDouble())
                    }
                    Core.cmd("multiLasso", *pts.toTypedArray())
                } else if (ad != null && ah != null) {
                    onAudioSelect(ad.id)
                    Core.cmd("audioMove", ad.id, max(0, ah.start + ad.dF))
                } else if (dg != null && h != null) {
                    val c = h.c
                    val track = rows.getOrNull(dg.row)?.track?.id ?: h.row.track.id
                    when (dg.mode) {
                        0 -> Core.cmd("moveContent", c.id, max(0, c.start + dg.dF), track)
                        1 -> { val ns = (c.start + dg.dF).coerceIn(0, c.end - 1); Core.cmd("trimContent", c.id, ns, c.end - ns) }
                        else -> Core.cmd("trimContent", c.id, c.start, max(1, c.dur + dg.dF))
                    }
                } else if (!moved && !inRuler && !lassoOn) {
                    when {
                        kh != null -> { onKey(kh); seekTimelineFrame((selC?.start ?: 0) + kh.second) }
                        ah != null -> { onAudioSelect(ah.id); seekTimelineFrame(ah.start) }
                        h != null -> { onAudioSelect(null); Core.cmd("selectContent", h.c.id); onKey(null) }
                        else -> { onAudioSelect(null); Core.cmd("selectContent", 0); seekTimelineFrame(frameAt(start.x)); onKey(null) }
                    }
                }
                dst = null
                audioDst = null
                lasso = emptyList()
            }
        },
    ) {
        drawRect(Panel)
        for (r in rows) {
            val y = rulerH + r.y - scrollY
            drawRect(if (r.index % 2 == 0) Color(0xFFF7F8FB) else Panel, Offset(0f, y), Size(size.width, rowH + r.lanes.size * laneH))
            val col = TrackColors[r.index % TrackColors.size]
            for (c in r.track.contents) {
                val dg = dst?.takeIf { it.id == c.id }
                var s = c.start
                var du = c.dur
                if (dg != null) when (dg.mode) { 0 -> s += dg.dF; 1 -> { s += dg.dF; du -= dg.dF }; else -> du += dg.dF }
                val x0 = s * ppf - scrollX
                val w = max(du, 1) * ppf
                val top = y + 6f * d
                drawRoundRect(col.copy(alpha = if (dg != null) 0.55f else 1f), Offset(x0, top), Size(w, rowH - 12f * d), CornerRadius(10f * d))
                c.ftracks.firstOrNull()?.frames?.forEach { f ->
                    val fx = x0 + f.start * ppf
                    if (ppf > 8f * d) drawLine(Color.White.copy(alpha = 0.55f), Offset(fx, top + 24f * d), Offset(fx, top + 34f * d), 2f)
                }
                drawText(tm, c.name, Offset(x0 + 8f * d, top + 5f * d), TextStyle(color = Color.White, fontSize = 11.sp), maxLines = 1, size = Size(max(10f, w - 12f * d), 20f * d))
                if (c.id == ui.sel || c.id in ui.multi) {
                    drawRoundRect(Accent, Offset(x0, top), Size(w, rowH - 12f * d), CornerRadius(10f * d), style = Stroke(3f * d))
                    drawRoundRect(Color.White, Offset(x0 + 3f * d, top + 14f * d), Size(4f * d, 16f * d), CornerRadius(2f * d))
                    drawRoundRect(Color.White, Offset(x0 + w - 7f * d, top + 14f * d), Size(4f * d, 16f * d), CornerRadius(2f * d))
                }
            }
            r.lanes.forEachIndexed { li, kt ->
                val ly = y + rowH + li * laneH
                val cy = ly + laneH / 2
                drawText(tm, KeyNames[kt.kind.coerceIn(0, 3)], Offset(4f * d, ly + 3f * d), TextStyle(color = Muted, fontSize = 9.sp))
                if (kt.keys.size > 1 && selC != null)
                    drawLine(col.copy(alpha = 0.5f), Offset((selC.start + kt.keys.first().frame) * ppf - scrollX, cy), Offset((selC.start + kt.keys.last().frame) * ppf - scrollX, cy), 3f * d)
                for (k in kt.keys) {
                    val cx = ((selC?.start ?: 0) + k.frame) * ppf - scrollX
                    val rr = 7f * d
                    val dia = Path().apply { moveTo(cx, cy - rr); lineTo(cx + rr, cy); lineTo(cx, cy + rr); lineTo(cx - rr, cy); close() }
                    drawPath(dia, if (selKey == (kt.kind to k.frame)) Accent else col)
                }
            }
        }
        // faixa de áudio separada dos conteúdos visuais
        val ay = audioTop()
        drawRect(Color(0xFFF0F6F5), Offset(0f, ay), Size(size.width, 44f * d))
        drawLine(Color(0xFFD5E5E1), Offset(0f, ay), Offset(size.width, ay), 1f)
        drawText(tm, "ÁUDIO", Offset(7f * d, ay + 3f * d), TextStyle(color = Muted, fontSize = 9.sp))
        for (clip in ui.audioClips) {
            val drag = audioDst?.takeIf { it.id == clip.id }
            val start = (clip.start + (drag?.dF ?: 0)).coerceAtLeast(0)
            val x = start * ppf - scrollX
            val width = max(1, clip.dur) * ppf
            val top = ay + 13f * d
            drawRoundRect(if (clip.id == selectedAudioId) Color(0xFF166D60) else Color(0xFF2D9C87), Offset(x, top), Size(width, 25f * d), CornerRadius(6f * d))
            if (clip.id == selectedAudioId) drawRoundRect(Accent, Offset(x, top), Size(width, 25f * d), CornerRadius(6f * d), style = Stroke(2f * d))
            drawText(tm, clip.name, Offset(x + 6f * d, top + 4f * d), TextStyle(color = Color.White, fontSize = 10.sp), maxLines = 1, size = Size(max(8f, width - 10f * d), 18f * d))
        }
        // régua
        drawRect(Panel, Offset.Zero, Size(size.width, rulerH))
        drawLine(Line, Offset(0f, rulerH), Offset(size.width, rulerH), 1f)
        val first = frameAt(0f)
        val last = frameAt(size.width) + 1
        for (f in first..last) {
            val x = f * ppf - scrollX
            if (f % ui.fps == 0) {
                drawLine(Muted, Offset(x, rulerH - 12f * d), Offset(x, rulerH), 2f)
                drawText(tm, "${f / ui.fps}s", Offset(x + 3f * d, 2f * d), TextStyle(color = Muted, fontSize = 10.sp))
            } else if (ppf > 9f * d) drawLine(Line, Offset(x, rulerH - 6f * d), Offset(x, rulerH), 1f)
        }
        // playhead
        val px = tr.playhead * ppf - scrollX
        drawLine(Accent, Offset(px, 0f), Offset(px, size.height), 2f * d)
        drawCircle(Accent, 7f * d, Offset(px, rulerH / 2))
        if (lasso.size > 1) drawPath(Path().apply { moveTo(lasso[0].x, lasso[0].y); lasso.drop(1).forEach { lineTo(it.x, it.y) }; close() }, Accent, style = Stroke(2f * d))
    }
}
