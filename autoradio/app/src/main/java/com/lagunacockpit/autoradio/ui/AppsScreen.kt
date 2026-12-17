package com.lagunacockpit.autoradio.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.grid.GridCells
import androidx.compose.foundation.lazy.grid.LazyVerticalGrid
import androidx.compose.foundation.lazy.grid.items
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.lagunacockpit.autoradio.AppEntry
import com.lagunacockpit.autoradio.Apps
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext

@Composable
fun AppsScreen() {
    val context = LocalContext.current
    var apps by remember { mutableStateOf<List<AppEntry>>(emptyList()) }
    var fav by remember { mutableStateOf(Apps.favorites(context)) }
    LaunchedEffect(Unit) { apps = withContext(Dispatchers.IO) { Apps.list(context) } }
    val shape = RoundedCornerShape(24.dp)
    Column(Modifier.fillMaxSize().background(C.glass, shape).border(1.dp, C.edge, shape).padding(16.dp)) {
        Label("Toutes les applis")
        Text("Appui long : ajouter ou retirer de l'accueil", style = t(14.sp, FontWeight.Medium, C.faint))
        LazyVerticalGrid(GridCells.Adaptive(108.dp), verticalArrangement = Arrangement.spacedBy(10.dp),
            modifier = Modifier.padding(top = 10.dp)) {
            items(apps, key = { it.pkg + it.activity }) { a ->
                AppTile(a, onClick = { Apps.launch(context, a) },
                    onLong = { fav = Apps.toggleFavorite(context, a.pkg) }, favorite = a.pkg in fav)
            }
        }
    }
}
