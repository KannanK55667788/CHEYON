import com.visteon.connect.core.protocol.DocumentWire
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.util.zip.CRC32
fun main(){
 val b=ByteArray(27){it.toByte()};val id=0x1234
 val s=DocumentWire.start(id,2,b);val q=ByteBuffer.wrap(s).order(ByteOrder.LITTLE_ENDIAN)
 check(s.size==20 && s[0]==1.toByte() && s[1]==9.toByte() && s[2]==1.toByte())
 check(q.getShort(3).toInt()==id && q.getInt(5)==27 && q.getInt(9)==CRC32().apply{update(b)}.value.toInt() && s[13]==2.toByte())
 check(DocumentWire.chunk(id,22,b).sliceArray(9..13).contentEquals(b.sliceArray(22..26)))
 check(DocumentWire.chunk(id,22,b).sliceArray(14..19).all{it==0.toByte()})
 fun ack(state:Int,off:Int,i:Int=id)=ByteBuffer.allocate(8).order(ByteOrder.LITTLE_ENDIAN).put(1).put(state.toByte()).putShort(i.toShort()).putInt(off).array()
 check(DocumentWire.decode(ack(1,11),id,27)?.offset==11)
 check(DocumentWire.decode(ack(3,27),id,27)?.state==3)
 check(DocumentWire.decode(ack(3,22),id,27)==null)
 check(DocumentWire.decode(ack(1,99),id,27)==null)
 check(DocumentWire.decode(ack(1,11,9),id,27)==null)
 check(DocumentWire.finish(id,27)[2]==3.toByte())
 check(runCatching{DocumentWire.start(id,0,ByteArray(65537))}.isFailure)
 println("PASS: document wire encoding, CRC, final partial chunk, matching ACK, bounds, completion validation")
}
