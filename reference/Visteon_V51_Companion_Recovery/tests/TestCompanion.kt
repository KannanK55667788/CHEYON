import com.visteon.connect.data.navigation.CompanionWire
import java.nio.ByteBuffer
import java.nio.ByteOrder
fun main(){
 val r=CompanionWire.route(7,listOf(11.0 to 76.0,11.001 to 76.002,11.002 to 76.0));check(r.size==2 && r[0][5].toInt()==2 && r[1][5].toInt()==1)
 check(CompanionWire.route(2,emptyList()).single()[5].toInt()==0)
 val t=CompanionWire.temp(1,-12.3);check(ByteBuffer.wrap(t).order(ByteOrder.LITTLE_ENDIAN).getShort(6).toInt()==-123)
 check(CompanionWire.text(3,9,"1234567890123456").size==2)
 check(CompanionWire.text(3,9,"").single().size==20)
 val z=CompanionWire.route(1,(0..500).map{11.0+it*0.00001 to 76.0+(it%2)*0.0001});check(z.size<=64)
 println("PASS: bounded route, text fragments, signed temperature, empty route")
}
