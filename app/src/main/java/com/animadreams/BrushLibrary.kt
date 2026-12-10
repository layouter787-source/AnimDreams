package com.animadreams

import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.*
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.window.Dialog
import androidx.compose.ui.window.DialogProperties

private data class BrushGroup(val name: String, val items: List<Pair<Int, String>>)

@Composable
fun BrushLibraryDialog(draw: DrawS, onDismiss: () -> Unit) {
    val groups = listOf(
        BrushGroup("DESENHO E TRAÇO", listOf(0 to "Grafite", 1 to "Nanquin", 2 to "G-Pen", 3 to "Marcador")),
        BrushGroup("AERÓGRAFOS", listOf(4 to "Aerógrafo suave", 5 to "Aerógrafo firme")),
        BrushGroup("LUZ E EFEITOS", listOf(6 to "Brilho difuso", 7 to "Neon", 8 to "Faíscas", 9 to "Estrelas")),
        BrushGroup("NATUREZA E VEGETAÇÃO", listOf(10 to "Folha", 11 to "Copa de árvore", 12 to "Pinheiro", 13 to "Relva")),
        BrushGroup("PINTURA E TEXTURA", listOf(14 to "Nuvens", 15 to "Aguarela", 16 to "Carvão", 17 to "Giz", 18 to "Pontos")),
        BrushGroup("FERRAMENTAS", listOf(19 to "Borracha suave", 20 to "Misturar")),
    )
    Dialog(onDismissRequest = onDismiss, properties = DialogProperties(usePlatformDefaultWidth = false)) {
        Surface(
            Modifier.fillMaxWidth(0.94f).widthIn(max = 560.dp).heightIn(max = 680.dp),
            shape = RoundedCornerShape(26.dp), color = Panel, shadowElevation = 20.dp,
        ) {
            Column(Modifier.fillMaxWidth().verticalScroll(rememberScrollState()).padding(18.dp)) {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Column(Modifier.weight(1f)) {
                        Text("Biblioteca de pincéis", color = Ink, fontSize = 22.sp, fontWeight = FontWeight.Bold)
                        Text("Pincéis agrupados por finalidade", color = Muted, fontSize = 12.sp)
                    }
                    TextButton(onClick = onDismiss) { Text("Fechar", color = Accent) }
                }
                Spacer(Modifier.height(10.dp))
                groups.forEach { group ->
                    Text(group.name, color = Muted, fontSize = 10.sp, fontWeight = FontWeight.Bold)
                    Spacer(Modifier.height(6.dp))
                    group.items.chunked(2).forEach { pair ->
                        Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                            pair.forEach { (id, label) ->
                                FilterChip(
                                    selected = draw.preset == id,
                                    onClick = { Core.cmd("brushPreset", id); onDismiss() },
                                    label = { Text(label, maxLines = 1) },
                                    modifier = Modifier.weight(1f),
                                )
                            }
                            if (pair.size == 1) Spacer(Modifier.weight(1f))
                        }
                    }
                    Spacer(Modifier.height(9.dp))
                }
                HorizontalDivider(color = Line)
                Spacer(Modifier.height(10.dp))
                Text("ESTABILIZAÇÃO DO TRAÇO", color = Muted, fontSize = 10.sp, fontWeight = FontWeight.Bold)
                Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                    listOf("Desligado" to 0, "Fluxo" to 1, "Corda" to 2).forEach { (name, id) ->
                        FilterChip(
                            selected = draw.stabilizer == id,
                            onClick = { Core.cmd("stabilizer", id) },
                            label = { Text(name, fontSize = 11.sp) },
                        )
                    }
                }
                if (draw.stabilizer == 1) {
                    Text("Suavidade ${(draw.streamline * 100).toInt()}%", color = Ink, fontSize = 12.sp)
                    Slider(draw.streamline, { Core.cmd("brushStreamline", it) }, valueRange = 0f..0.95f,
                        colors = SliderDefaults.colors(thumbColor = Accent, activeTrackColor = Accent))
                } else if (draw.stabilizer == 2) {
                    Text("Comprimento da corda: ${draw.ropeLength.toInt()} px", color = Ink, fontSize = 12.sp)
                    Slider(draw.ropeLength, { Core.cmd("ropeLength", it) }, valueRange = 4f..120f,
                        colors = SliderDefaults.colors(thumbColor = Accent, activeTrackColor = Accent))
                    Text("A ponta do traço segue o cursor através de uma corda virtual. Quanto maior o comprimento, maior a filtragem.", color = Muted, fontSize = 11.sp)
                } else {
                    Text("O traço segue diretamente a caneta.", color = Muted, fontSize = 11.sp)
                }
                Spacer(Modifier.height(4.dp))
            }
        }
    }
}
