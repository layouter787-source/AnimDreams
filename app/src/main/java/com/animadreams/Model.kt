package com.animadreams

import org.json.JSONArray
import org.json.JSONObject

// Estado somente-leitura enviado pelo núcleo C++ (JSON). A UI nunca altera o modelo diretamente.
data class MovieItem(val path: String, val name: String, val w: Int, val h: Int, val fps: Int, val frames: Int, val thumb: String)
data class Transport(val playhead: Int = 0, val playing: Boolean = false, val drawLocal: Int = 0, val export: Int = 0)
data class Frame(val start: Int, val dur: Int, val art: Int, val ver: Long)
data class AudioClipS(val id: Int, val name: String, val path: String, val start: Int, val dur: Int, val gain: Float) { val end get() = start + dur }
data class FTrack(val name: String, val visible: Boolean, val opacity: Float, val frames: List<Frame>)
data class KeyS(val frame: Int, val ease: Int, val v: List<Float>)
data class KeyTrackS(val kind: Int, val keys: List<KeyS>)
data class ContentS(
    val id: Int, val type: Int, val name: String, val start: Int, val dur: Int,
    val ftracks: List<FTrack>, val keys: List<KeyTrackS>,
) { val end get() = start + dur }
data class TrackS(val id: Int, val name: String, val visible: Boolean, val contents: List<ContentS>)
data class DrawS(
    val content: Int, val ft: Int, val tool: Int, val size: Float, val opacity: Float, val hardness: Float,
    val color: Int, val onionOn: Boolean, val smoothing: Float = 0.35f,
    val stabilizer: Int = 1, val preset: Int = 0,
    val brushId: String = "", val brushReady: Boolean = false,
)
data class Ui(
    val open: Boolean = false, val name: String = "", val fps: Int = 12, val w: Int = 1920, val h: Int = 1080,
    val duration: Int = 12, val mode: Int = 0, val space: Int = 0, val sel: Int = 0, val multi: Set<Int> = emptySet(),
    val canUndo: Boolean = false, val canRedo: Boolean = false, val clip: Boolean = false, val motionFilter: Float = 0.3f,
    val tracks: List<TrackS> = emptyList(), val draw: DrawS = DrawS(0, 0, 0, 14f, 1f, 0.85f, 0xFF14151A.toInt(), true),
    val version: Long = 0, val audioClips: List<AudioClipS> = emptyList(),
) {
    val selected: ContentS? get() = tracks.firstNotNullOfOrNull { t -> t.contents.firstOrNull { it.id == sel } }
    val drawing: ContentS? get() = tracks.firstNotNullOfOrNull { t -> t.contents.firstOrNull { it.id == draw.content } }
}

private fun <T> JSONArray.mapObj(f: (JSONObject) -> T) = List(length()) { f(getJSONObject(it)) }

fun parseMovies(json: String): List<MovieItem> = JSONArray(json).mapObj {
    MovieItem(it.getString("path"), it.getString("name"), it.optInt("w"), it.optInt("h"), it.optInt("fps"), it.optInt("frames"), it.optString("thumb"))
}

fun parseUi(json: String, version: Long): Ui {
    val o = JSONObject(json)
    if (!o.optBoolean("open")) return Ui(version = version)
    val m = o.getJSONObject("movie")
    val d = o.getJSONObject("draw")
    val audio = o.optJSONArray("audio")?.mapObj { a ->
        AudioClipS(a.getInt("id"), a.getString("name"), a.getString("path"), a.getInt("start"), a.getInt("dur"), a.optDouble("gain", 1.0).toFloat())
    } ?: emptyList()
    val tracks = o.getJSONArray("tracks").mapObj { t ->
        TrackS(t.getInt("id"), t.getString("name"), t.getBoolean("visible"), t.getJSONArray("contents").mapObj { c ->
            ContentS(
                c.getInt("id"), c.getInt("type"), c.getString("name"), c.getInt("start"), c.getInt("dur"),
                c.getJSONArray("ftracks").mapObj { f ->
                    FTrack(f.getString("name"), f.getBoolean("visible"), f.getDouble("opacity").toFloat(),
                        f.getJSONArray("frames").let { fr -> List(fr.length()) { i -> fr.getJSONArray(i).let { a -> Frame(a.getInt(0), a.getInt(1), a.getInt(2), a.getLong(3)) } } })
                },
                c.getJSONArray("keys").mapObj { k ->
                    KeyTrackS(k.getInt("kind"), k.getJSONArray("keys").let { ks ->
                        List(ks.length()) { i -> ks.getJSONArray(i).let { a -> KeyS(a.getInt(0), a.getInt(1), List(a.length() - 2) { p -> a.getDouble(p + 2).toFloat() }) } }
                    })
                },
            )
        })
    }
    return Ui(
        true, m.getString("name"), m.getInt("fps"), m.getInt("w"), m.getInt("h"), m.getInt("duration"),
        o.getInt("mode"), o.getInt("space"), o.getInt("sel"),
        o.getJSONArray("multi").let { a -> List(a.length()) { a.getInt(it) }.toSet() },
        o.getBoolean("canUndo"), o.getBoolean("canRedo"), o.getBoolean("clip"), o.getDouble("motionFilter").toFloat(), tracks,
        DrawS(d.getInt("content"), d.getInt("ft"), d.getInt("tool"), d.getDouble("size").toFloat(), d.getDouble("opacity").toFloat(),
            d.getDouble("hardness").toFloat(), d.getLong("color").toInt(), d.getBoolean("onionOn"),
            d.optDouble("smoothing", 0.35).toFloat(), d.optInt("stabilizer", 1), d.optInt("preset", 0),
            d.optString("brushId", ""), d.optBoolean("brushReady", false)),
        version, audio,
    )
}
