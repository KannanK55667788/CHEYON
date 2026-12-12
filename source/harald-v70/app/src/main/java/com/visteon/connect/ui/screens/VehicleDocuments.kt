package com.visteon.connect.ui.screens

import android.content.Context
import android.net.Uri
import android.provider.OpenableColumns
import android.os.SystemClock
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import kotlinx.coroutines.CancellationException
import com.visteon.connect.core.ble.BleVehicleClient
import com.visteon.connect.core.ble.GattResult
import com.visteon.connect.core.ble.BleLinkState
import com.visteon.connect.core.protocol.DocumentWire
import java.io.ByteArrayOutputStream
import kotlin.random.Random

private fun readFile(context: Context, uri: Uri): ByteArray = context.contentResolver.openInputStream(uri)?.use { input ->
    val out=ByteArrayOutputStream();val buf=ByteArray(4096)
    while(true){val n=input.read(buf);if(n<0)break;if(out.size()+n>DocumentWire.MAX_BYTES)error("File exceeds 64 KiB. Use a smaller sample PDF or image.");out.write(buf,0,n)}
    out.toByteArray()
} ?: error("Cannot read file")

private suspend fun uploadDocument(context:Context, uri:Uri, slot:Int, ble:BleVehicleClient, progress:(Int,String)->Unit) {
    val session=ble.session.value?.id ?: error("Connect and approve HARALD first")
    check(ble.hasDocumentUpload()){"Vehicle needs the V52/V53 document receiver (550B)."}
    val bytes=withContext(Dispatchers.IO){readFile(context,uri)}
    require(bytes.isNotEmpty()){ "Empty file" }
    val pdf=bytes.take(5).toByteArray().contentEquals("%PDF-".toByteArray())
    val png=bytes.take(8).toByteArray().contentEquals(byteArrayOf(0x89.toByte(),80,78,71,13,10,26,10))
    val jpeg=bytes.take(3).toByteArray().contentEquals(byteArrayOf(0xff.toByte(),0xd8.toByte(),0xff.toByte()))
    require(pdf||png||jpeg){"Select a valid PDF, PNG or JPEG"}
    val id=Random.nextInt(1,65536)
    fun checkSession(){check(ble.session.value?.id==session){"Connection lost; reconnect and retry"}}
    suspend fun send(p:ByteArray){checkSession();val r=ble.writeCompanion(p);check(r is GattResult.Success){"BLE write failed: $r. Reconnect and retry."}}
    suspend fun status():DocumentWire.Status?{checkSession();return DocumentWire.decode(ble.readDocumentStatus(),id,bytes.size)}
    val start=DocumentWire.start(id,slot,bytes)
    var ready=false
    repeat(8){if(!ready){send(start);delay(400);val z=status();if(z?.state==4)error("Receiver rejected upload. Check fresh CHEYON authorization and approved connection.");ready=z?.state==1}}
    check(ready){"No guest acknowledgement. Check cheyon-documents.service and V52 relay."}
    var offset=0;var failures=0
    val deadline=SystemClock.elapsedRealtime()+30*60*1000L
    while(offset<bytes.size){
        check(SystemClock.elapsedRealtime()<deadline){"Upload timed out; choose a smaller file"}
        val base=offset;var sent=offset
        // Pace raw UART and allow telemetry/navigation reads between small batches.
        repeat(4){if(sent<bytes.size){send(DocumentWire.chunk(id,sent,bytes));sent=minOf(bytes.size,sent+DocumentWire.CHUNK_BYTES);delay(60)}}
        delay(150);val z=status()
        if(z?.state==4)error("Upload rejected or authorization expired")
        if(z?.state==1&&z.offset in base..sent)offset=z.offset
        if(offset==base){failures++;check(failures<10){"No receiver progress. Check BLE connection and Debian receiver."};delay(300)}else failures=0
        progress(offset*100/bytes.size,"${offset} / ${bytes.size} bytes acknowledged")
    }
    progress(100,"Creating preview on CHEYON…")
    repeat(75){if(it%4==0)send(DocumentWire.finish(id,bytes.size));delay(1000);val z=status();if(z?.state==3)return;if(z?.state==4)error("Preview conversion failed or authorization expired")}
    error("Preview confirmation not received; inspect CHEYON document receiver")
}

@Composable
fun VehicleDocuments(ble:BleVehicleClient, media:com.visteon.connect.VideoSoundController){
    val context=LocalContext.current;val scope=rememberCoroutineScope()
    val link by ble.connection.collectAsStateWithLifecycle()
    val connected=link.state==BleLinkState.READY
    val supported=connected&&ble.hasDocumentUpload()
    val permission by media.status.collectAsStateWithLifecycle()
    var allowed by remember{mutableStateOf(false)}
    LaunchedEffect(permission,connected){while(true){allowed=connected&&media.documentAllowed(ble.session.value?.id);delay(250)}}
    val categories=listOf("Registration","Insurance","Driving licence","Pollution certificate","Service records")
    var slot by rememberSaveable{mutableStateOf(0)};var menu by remember{mutableStateOf(false)}
    var selectedUri by rememberSaveable{mutableStateOf<String?>(null)};var filename by rememberSaveable{mutableStateOf("")};var fileSize by rememberSaveable{mutableStateOf<Long?>(null)}
    val selected = selectedUri?.let(Uri::parse)
    var status by remember{mutableStateOf("")};var pct by remember{mutableStateOf(0)};var busy by remember{mutableStateOf(false)}
    val picker=rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()){uri->
        selectedUri=uri?.toString(); pct=0
        if(uri!=null)runCatching{context.contentResolver.takePersistableUriPermission(uri,android.content.Intent.FLAG_GRANT_READ_URI_PERMISSION)}
        fileSize=uri?.let{u->runCatching{context.contentResolver.query(u,arrayOf(OpenableColumns.SIZE),null,null,null)?.use{if(it.moveToFirst()&&!it.isNull(0))it.getLong(0) else null}}.getOrNull()}
        filename=uri?.let{u->runCatching{context.contentResolver.query(u,arrayOf(OpenableColumns.DISPLAY_NAME),null,null,null)?.use{if(it.moveToFirst())it.getString(0) else null}}.getOrNull() ?: "Selected document"}.orEmpty()
        status=if(uri!=null)"File selected" else "No file selected"
    }
    Column(Modifier.fillMaxWidth().verticalScroll(rememberScrollState()),verticalArrangement=Arrangement.spacedBy(8.dp)){
        Text("Vehicle documents",style=MaterialTheme.typography.titleLarge)
        Text("PDF, PNG or JPEG · Maximum 64 KiB")
        Text(when{!connected->"Connect and approve HARALD first";!supported->"Vehicle document receiver update required (550B)";!allowed->"Waiting for fresh CHEYON upload permission (Park / isolated bench)";permission?.bench==true->"Isolated bench — synthetic documents only";else->"Ready to upload"},color=MaterialTheme.colorScheme.onSurface)
        Box{OutlinedButton(onClick={menu=true},enabled=!busy){Text(categories[slot])};DropdownMenu(expanded=menu,onDismissRequest={menu=false}){categories.forEachIndexed{i,v->DropdownMenuItem(text={Text(v)},onClick={slot=i;menu=false})}}}
        OutlinedButton(onClick={picker.launch(arrayOf("application/pdf","image/png","image/jpeg"))},enabled=!busy){Text("Choose document")}
        if(filename.isNotBlank())Text(filename + (fileSize?.let { " · $it bytes" } ?: ""))
        Button(modifier=Modifier.fillMaxWidth(),enabled=!busy,onClick={
            val uri=selected
            if(uri==null){status="Choose a document first.";return@Button}
            if(!connected){status="Connect and approve HARALD first.";return@Button}
            if(!supported){status="Pi GATT update required: characteristic 550B missing. Deploy V52/V53 GATT and receiver, then reconnect.";return@Button}
            if(!media.documentAllowed(ble.session.value?.id)){status="CHEYON upload permission unavailable. Approve phone, check Wi-Fi and Park or isolated bench mode.";return@Button}
            if((fileSize?:0)>DocumentWire.MAX_BYTES){status="File exceeds 64 KiB. Choose a smaller sample.";return@Button}
            busy=true;pct=0;status="Starting upload…";scope.launch{try{uploadDocument(context,uri,slot,ble){p,m->pct=p;status=m};status="Uploaded. Open Settings → Documents on CHEYON.";selectedUri=null;filename="";fileSize=null}catch(e:CancellationException){throw e}catch(e:Exception){status=e.message?:"Upload failed"}finally{busy=false}}}){Text("Upload to CHEYON")}
        if(busy||pct>0){LinearProgressIndicator(progress={pct/100f},modifier=Modifier.fillMaxWidth());Text("$pct%")}
        if(status.isNotBlank())Text(status)
        Text("Use synthetic documents only: prototype BLE is not encrypted. Larger files can take several minutes. Upload is complete only after CHEYON confirms preview storage.",style=MaterialTheme.typography.bodySmall)
        Spacer(Modifier.height(16.dp))
    }
}
