package com.example.ridecare

import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.Scaffold
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import com.example.ridecare.ui.theme.RideCARETheme
import com.google.firebase.auth.FirebaseAuth

class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()
        setContent {
            RideCARETheme {
                // o Firebase guarda a sessão: se já fez login antes, entra direto
                var autenticado by remember {
                    mutableStateOf(FirebaseAuth.getInstance().currentUser != null)
                }

                Scaffold(modifier = Modifier.fillMaxSize()) { innerPadding ->
                    if (autenticado) {
                        ListaViaturasScreen(
                            onSair = {
                                FirebaseAuth.getInstance().signOut()
                                autenticado = false
                            },
                            modifier = Modifier.padding(innerPadding)
                        )
                    } else {
                        LoginScreen(
                            onLoginOk = { autenticado = true },
                            modifier = Modifier.padding(innerPadding)
                        )
                    }
                }
            }
        }
    }
}