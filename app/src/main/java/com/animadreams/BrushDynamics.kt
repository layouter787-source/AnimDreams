package com.animadreams

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.unit.dp

private val dynamicTargets = listOf("Tamanho", "Opacidade", "Ângulo", "Espaçamento", "Dispersão")
private val dynamicSensors = listOf(
    "Pressão", "Pressão máxima", "Velocidade", "Inclinação X", "Inclinação Y",
    "Direção da inclinação", "Elevação da inclinação", "Ângulo do traço", "Rotação",
    "Distância", "Tempo", "Fade", "Aleatório por dab", "Aleatório por traço", "Pressão tangencial (sem suporte Android)"
)
private val dynamicCombinations = listOf("Multiplicar", "Somar", "Máximo", "Mínimo", "Diferença")

@Composable
fun BrushDynamicsPanel(draw: DrawS, modifier: Modifier = Modifier) {
    var targetIndex by remember { mutableIntStateOf(0) }
    var slotIndex by remember { mutableIntStateOf(0) }
    var sensorMenu by remember { mutableStateOf(false) }
    var combineMenu by remember { mutableStateOf(false) }

    val target = draw.dynamics.getOrNull(targetIndex)
    val rule = target?.sensors?.getOrNull(slotIndex) ?: BrushSensorCurveS()
    val combine = target?.combine ?: 0

    fun push(next: BrushSensorCurveS) {
        val curve = (0..4).map { i -> next.curve.getOrElse(i) { i * 0.25f }.coerceIn(0f, 1f) }
        Core.cmd(
            "brushDynamicSensor",
            targetIndex, slotIndex, if (next.enabled) 1 else 0, next.sensor,
            next.strength, curve[0], curve[1], curve[2], curve[3], curve[4]
        )
    }

    Column(
        modifier.verticalScroll(rememberScrollState()),
        verticalArrangement = Arrangement.spacedBy(8.dp)
    ) {
        Text("Dinâmica do pincel", color = Color.White, style = MaterialTheme.typography.titleSmall)
        Text(
            "Cada propriedade tem sensores e uma curva independente. Podes combinar até três sensores por propriedade.",
            color = Muted, style = MaterialTheme.typography.bodySmall
        )
        Row(
            Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()),
            horizontalArrangement = Arrangement.spacedBy(4.dp)
        ) {
            dynamicTargets.forEachIndexed { index, label ->
                FilterChip(
                    selected = targetIndex == index,
                    onClick = { targetIndex = index; slotIndex = 0 },
                    label = { Text(label, maxLines = 1) }
                )
            }
        }
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(5.dp)) {
            Text("Sensor", color = Color.White, style = MaterialTheme.typography.labelMedium)
            (0..2).forEach { slot ->
                FilterChip(
                    selected = slotIndex == slot,
                    onClick = { slotIndex = slot },
                    label = { Text("${slot + 1}") }
                )
            }
            Spacer(Modifier.weight(1f))
            Switch(checked = rule.enabled, onCheckedChange = { push(rule.copy(enabled = it)) })
        }
        Box {
            TextButton(onClick = { sensorMenu = true }) {
                Text(dynamicSensors.getOrElse(rule.sensor) { dynamicSensors.first() })
            }
            DropdownMenu(expanded = sensorMenu, onDismissRequest = { sensorMenu = false }) {
                dynamicSensors.forEachIndexed { index, label ->
                    DropdownMenuItem(
                        text = { Text(label) },
                        onClick = { sensorMenu = false; push(rule.copy(sensor = index)) }
                    )
                }
            }
        }
        Row(verticalAlignment = Alignment.CenterVertically) {
            Text("Intensidade", color = Color.White, style = MaterialTheme.typography.labelSmall, modifier = Modifier.weight(1f))
            Text("${(rule.strength * 100).toInt()}%", color = Muted, style = MaterialTheme.typography.labelSmall)
        }
        Slider(
            value = rule.strength.coerceIn(0f, 1f),
            onValueChange = { push(rule.copy(strength = it)) },
            valueRange = 0f..1f,
            colors = SliderDefaults.colors(thumbColor = Accent, activeTrackColor = Accent)
        )
        Text("Curva de resposta", color = Color.White, style = MaterialTheme.typography.labelMedium)
        DynamicCurvePreview(rule.curve)
        Row(
            Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()),
            horizontalArrangement = Arrangement.spacedBy(5.dp)
        ) {
            (0..4).forEach { i ->
                val point = rule.curve.getOrElse(i) { i * 0.25f }.coerceIn(0f, 1f)
                Column(Modifier.width(62.dp), horizontalAlignment = Alignment.CenterHorizontally) {
                    Text("${i * 25}%", color = Muted, style = MaterialTheme.typography.labelSmall)
                    Text("${(point * 100).toInt()}", color = Color.White, style = MaterialTheme.typography.labelSmall)
                    Slider(
                        value = point,
                        onValueChange = { value ->
                            val points = (0..4).map { p -> rule.curve.getOrElse(p) { p * 0.25f } }.toMutableList()
                            points[i] = value
                            push(rule.copy(curve = points))
                        },
                        valueRange = 0f..1f,
                        colors = SliderDefaults.colors(thumbColor = Accent, activeTrackColor = Accent)
                    )
                }
            }
        }
        Row(verticalAlignment = Alignment.CenterVertically) {
            Text("Combinação dos sensores", color = Color.White, style = MaterialTheme.typography.labelSmall, modifier = Modifier.weight(1f))
            Box {
                TextButton(onClick = { combineMenu = true }) {
                    Text(dynamicCombinations.getOrElse(combine) { "Multiplicar" })
                }
                DropdownMenu(expanded = combineMenu, onDismissRequest = { combineMenu = false }) {
                    dynamicCombinations.forEachIndexed { index, label ->
                        DropdownMenuItem(
                            text = { Text(label) },
                            onClick = {
                                combineMenu = false
                                Core.cmd("brushDynamicCombine", targetIndex, index)
                            }
                        )
                    }
                }
            }
        }
        Text(
            "Velocidade e inclinação dependem dos dados enviados pela caneta/dispositivo. Sensores sem suporte físico não são simulados.",
            color = Muted, style = MaterialTheme.typography.labelSmall
        )
        TextButton(onClick = { Core.cmd("brushDynamicsReset") }) {
            Text("Repor todas as dinâmicas")
        }
    }
}

@Composable
private fun DynamicCurvePreview(values: List<Float>) {
    Canvas(
        Modifier.fillMaxWidth().height(76.dp).clip(RoundedCornerShape(8.dp))
    ) {
        drawRect(Color(0xFF202126))
        val left = 7.dp.toPx()
        val top = 7.dp.toPx()
        val w = size.width - left * 2
        val h = size.height - top * 2
        drawLine(Line, Offset(left, top + h), Offset(left + w, top + h), 1.dp.toPx())
        drawLine(Line, Offset(left, top), Offset(left, top + h), 1.dp.toPx())
        val points = (0..4).map { i ->
            Offset(left + w * i / 4f, top + h * (1f - values.getOrElse(i) { i * 0.25f }.coerceIn(0f, 1f)))
        }
        val path = Path()
        points.forEachIndexed { index, p ->
            if (index == 0) path.moveTo(p.x, p.y) else path.lineTo(p.x, p.y)
        }
        drawPath(path, Accent, style = Stroke(width = 2.dp.toPx()))
        points.forEach { drawCircle(Color.White, radius = 3.dp.toPx(), center = it) }
    }
}
