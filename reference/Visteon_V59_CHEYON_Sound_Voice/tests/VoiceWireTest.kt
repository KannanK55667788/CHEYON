import com.visteon.connect.VoiceWire
import java.io.*
fun main(){
 val key="a".repeat(32)
 fun call(reply:ByteArray,continuous:Boolean=true,pcm:ByteArray=ByteArray(0)):ByteArray {
    val out=ByteArrayOutputStream();val data=VoiceWire.exchange(ByteArrayInputStream(reply),out,key,pcm,continuous)
    val input=DataInputStream(ByteArrayInputStream(out.toByteArray()));val magic=ByteArray(4);input.readFully(magic);check(String(magic)==if(continuous)"CHV2" else "CHV1");check(input.skipBytes(32)==32);check(input.readInt()==pcm.size);return data
 }
 check(call(byteArrayOf(0,0,0,0,0),false).isEmpty())
 check(call(byteArrayOf(0,0,0,0,3,1,2,3)).contentEquals(byteArrayOf(1,2,3)))
 check(runCatching{call(byteArrayOf())}.exceptionOrNull() is EOFException)
 check(VoiceWire.describe(EOFException()).contains("EOF"))
 check(runCatching{call(byteArrayOf(1,0,0,0,3,98,97,100))}.exceptionOrNull()?.message=="bad")
 val event=VoiceWire.event("playing");check(event.size==3200);check(String(event).startsWith("CHEYON-EVENT-V58:playing"))
 println("PASS: Kotlin wire framing, CHV1 empty reply, WAV bytes, EOF diagnostics, server error, event payload")
}
