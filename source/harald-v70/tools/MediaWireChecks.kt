import com.visteon.connect.MediaWire
import com.visteon.connect.AudioPriority
import com.visteon.connect.VoiceWire
import java.nio.ByteBuffer
import java.io.ByteArrayInputStream
import java.io.ByteArrayOutputStream
fun main(){
    val p=MediaWire.request("asset 2 131072")
    check(p.size==3200 && String(p).trimEnd('\u0000')=="CHEYON-MEDIA-V66:asset 2 131072")
    check(runCatching{MediaWire.request("asset 3 0")}.isFailure)
    val block=ByteBuffer.allocate(8+3).putInt(131075).putInt(131072).put(byteArrayOf(4,5,6)).array()
    check(MediaWire.block(block,131075,131072).contentEquals(byteArrayOf(4,5,6)))
    check(runCatching{MediaWire.block(block,131075,0)}.isFailure)
    check(runCatching{MediaWire.block(block,131076,131072)}.isFailure)
    check(MediaWire.sha("abc".toByteArray())=="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad")
    check(MediaWire.fresh(181,500)&&!MediaWire.fresh(1000,500)&&!MediaWire.fresh(-1,0))
    check(MediaWire.target(1000,181,50,5000)==1231L)
    check(MediaWire.target(4900,181,50,5000)==5000L)
    check(!MediaWire.correctDrift(2000,100,2000))
    check(!MediaWire.correctDrift(2000,3000,200))
    check(!MediaWire.correctDrift(500,3000,3000))
    check(MediaWire.correctDrift(1000,3000,3000))
    val reply=ByteBuffer.allocate(8).put(0.toByte()).putInt(3).put(byteArrayOf(1,2,3)).array()
    val out=ByteArrayOutputStream()
    check(VoiceWire.exchange(ByteArrayInputStream(reply),out,"a".repeat(32),p,true).contentEquals(byteArrayOf(1,2,3)))
    check(out.size()==3240&&String(out.toByteArray().copyOfRange(0,4))=="CHV2")
    AudioPriority.beginNavigation();check(AudioPriority.blocksVoice());val g=AudioPriority.navGeneration
    AudioPriority.beginNavigation();check(AudioPriority.navGeneration==g)
    AudioPriority.endNavigation();check(AudioPriority.blocksVoice());Thread.sleep(450);check(!AudioPriority.blocksVoice())
    AudioPriority.video=true;check(AudioPriority.blocksVoice());AudioPriority.video=false
    AudioPriority.music=true;check(AudioPriority.blocksVoice());AudioPriority.music=false
    println("V70 media framing, block validation, SHA-256, freshness, timing and priority checks passed")
}
