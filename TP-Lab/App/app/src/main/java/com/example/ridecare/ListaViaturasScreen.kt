package com.example.ridecare

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.material3.Button
import androidx.compose.material3.Card
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import com.google.firebase.database.DataSnapshot
import com.google.firebase.database.DatabaseError
import com.google.firebase.database.FirebaseDatabase
import com.google.firebase.database.ValueEventListener
import kotlin.math.abs

private data class InfoViatura(val matricula: String, val condutorId: String)

private data class EstadoViatura(
    val ocupantes: Int,
    val aceleracao: Double,
    val tendencia: String,
    val emergencia: Boolean
)

data class Viatura(
    val id: String,
    val matricula: String,
    val condutor: String,
    val ocupantes: Int,
    val tendencia: String,
    val emergencia: Boolean,
    val emMovimento: Boolean,
    val temDados: Boolean
)

@Composable
fun ListaViaturasScreen(onSair: () -> Unit, modifier: Modifier = Modifier) {
    var infos by remember { mutableStateOf<Map<String, InfoViatura>>(emptyMap()) }
    var nomes by remember { mutableStateOf<Map<String, String>>(emptyMap()) }
    var estados by remember { mutableStateOf<Map<String, EstadoViatura>>(emptyMap()) }
    var erro by remember { mutableStateOf<String?>(null) }

    DisposableEffect(Unit) {
        val db = FirebaseDatabase.getInstance().reference

        val refViaturas = db.child("viaturas")
        val lViaturas = object : ValueEventListener {
            override fun onDataChange(s: DataSnapshot) {
                infos = s.children.mapNotNull { c ->
                    val id = c.key ?: return@mapNotNull null
                    id to InfoViatura(
                        matricula = c.child("matricula").getValue(String::class.java) ?: "",
                        condutorId = c.child("condutorId").getValue(String::class.java) ?: ""
                    )
                }.toMap()
            }
            override fun onCancelled(e: DatabaseError) { erro = e.message }
        }

        val refCondutores = db.child("condutores")
        val lCondutores = object : ValueEventListener {
            override fun onDataChange(s: DataSnapshot) {
                nomes = s.children.mapNotNull { c ->
                    val id = c.key ?: return@mapNotNull null
                    id to (c.child("nome").getValue(String::class.java) ?: id)
                }.toMap()
            }
            override fun onCancelled(e: DatabaseError) { erro = e.message }
        }

        val refEstado = db.child("estado")
        val lEstado = object : ValueEventListener {
            override fun onDataChange(s: DataSnapshot) {
                estados = s.children.mapNotNull { c ->
                    val id = c.key ?: return@mapNotNull null
                    id to EstadoViatura(
                        ocupantes = (c.child("ocupantes").value as? Number)?.toInt() ?: 0,
                        aceleracao = (c.child("aceleracao").value as? Number)?.toDouble() ?: 0.0,
                        tendencia = c.child("tendencia").getValue(String::class.java) ?: "",
                        emergencia = c.child("emergencia").value as? Boolean ?: false
                    )
                }.toMap()
            }
            override fun onCancelled(e: DatabaseError) { erro = e.message }
        }

        refViaturas.addValueEventListener(lViaturas)
        refCondutores.addValueEventListener(lCondutores)
        refEstado.addValueEventListener(lEstado)

        onDispose {
            refViaturas.removeEventListener(lViaturas)
            refCondutores.removeEventListener(lCondutores)
            refEstado.removeEventListener(lEstado)
        }
    }

    val viaturas = infos.map { (id, info) ->
        val est = estados[id]
        Viatura(
            id = id,
            matricula = info.matricula,
            condutor = nomes[info.condutorId] ?: "Sem condutor",
            ocupantes = est?.ocupantes ?: 0,
            tendencia = est?.tendencia ?: "",
            emergencia = est?.emergencia ?: false,
            // em movimento = aceleração diferente de ~0 (ajusta o limiar se quiseres)
            emMovimento = est != null && abs(est.aceleracao) > 0.5,
            temDados = est != null
        )
    }.sortedBy { it.id }

    Column(modifier = modifier.fillMaxSize().padding(16.dp)) {
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.SpaceBetween,
            verticalAlignment = Alignment.CenterVertically
        ) {
            Text("Viaturas", style = MaterialTheme.typography.headlineMedium)
            Button(onClick = onSair) { Text("Sair") }
        }

        erro?.let {
            Text(
                "Erro: $it",
                color = MaterialTheme.colorScheme.error,
                modifier = Modifier.padding(top = 8.dp)
            )
        }

        LazyColumn(
            modifier = Modifier.padding(top = 12.dp),
            verticalArrangement = Arrangement.spacedBy(12.dp)
        ) {
            items(viaturas, key = { it.id }) { v -> CartaoViatura(v) }
        }
    }
}

@Composable
private fun CartaoViatura(v: Viatura) {
    Card(modifier = Modifier.fillMaxWidth()) {
        Column(modifier = Modifier.padding(16.dp)) {
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.SpaceBetween
            ) {
                Text("${v.id}  ·  ${v.matricula}", style = MaterialTheme.typography.titleMedium)
                if (v.emergencia) {
                    Text(
                        "EMERGÊNCIA",
                        color = MaterialTheme.colorScheme.error,
                        style = MaterialTheme.typography.titleSmall
                    )
                }
            }
            Text("Condutor: ${v.condutor}")
            if (v.temDados) {
                Text("Ocupantes: ${v.ocupantes}")
                Text("Estado: ${if (v.emMovimento) "Em movimento" else "Parada"}  (${v.tendencia})")
            } else {
                Text("Sem dados do aparelho")
            }
        }
    }
}