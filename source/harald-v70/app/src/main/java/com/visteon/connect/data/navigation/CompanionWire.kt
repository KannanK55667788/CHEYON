package com.visteon.connect.data.navigation
import java.nio.ByteBuffer
import java.nio.ByteOrder
object CompanionWire {
    fun packet(kind: Int, seq: Int, part: Int=0, count: Int=1): ByteArray = ByteArray(20).also { it[0]=1;it[1]=kind.toByte();it[2]=seq.toByte();it[3]=part.toByte();it[4]=count.toByte() }
    fun text(kind:Int,seq:Int,text:String):List<ByteArray>{
        val b=text.map { if(it.code in 32..126) it else '?' }.joinToString("").take(120).toByteArray(Charsets.US_ASCII)
        val count=((b.size+14)/15).coerceAtLeast(1)
        return (0 until count).map { i -> packet(kind,seq,i,count).also { b.copyInto(it,5,i*15,minOf(b.size,(i+1)*15)) } }
    }
    /** Keep actual provider text readable by the native ASCII displays. No invented names. */
    fun roadLabel(vararg candidates: String?): String {
        for (candidate in candidates) {
            if (candidate.isNullOrBlank()) continue
            val clean=java.text.Normalizer.normalize(candidate,java.text.Normalizer.Form.NFKD)
                .replace(Regex("\\p{M}+"), "")
                .map { if(it.code in 32..126) it else ' ' }.joinToString("")
                .replace(Regex(" +")," ").trim()
            if(clean.any { it in 'A'..'Z' || it in 'a'..'z' || it in '0'..'9' }) return clean.take(60)
        }
        return "Road name unavailable"
    }
    fun temp(seq:Int,t:Double?):ByteArray=packet(2,seq).also { if(t!=null&&t.isFinite()&&t in -90.0..70.0){it[5]=1; ByteBuffer.wrap(it).order(ByteOrder.LITTLE_ENDIAN).putShort(6,kotlin.math.round(t*10).toInt().toShort())} }
    fun media(seq:Int,valid:Boolean,playing:Boolean,pos:Long,duration:Long):ByteArray=packet(6,seq).also { it[5]=if(valid)1 else 0;it[6]=if(playing)1 else 0;ByteBuffer.wrap(it).order(ByteOrder.LITTLE_ENDIAN).putInt(7,pos.coerceIn(0,86400).toInt()).putInt(11,duration.coerceIn(0,86400).toInt()) }
    fun position(seq:Int,lat:Double?,lon:Double?,arrival:Int,paused:Boolean=false,bearing:Double?=null,wheel:Boolean=false):ByteArray=packet(7,seq).also { if(lat!=null&&lon!=null&&lat.isFinite()&&lon.isFinite()&&lat in -85.0..85.0&&lon in -180.0..180.0&&arrival in 0..1439){it[5]=1;ByteBuffer.wrap(it).order(ByteOrder.LITTLE_ENDIAN).putInt(6,kotlin.math.round(lat*1e6).toInt()).putInt(10,kotlin.math.round(lon*1e6).toInt()).putShort(14,arrival.toShort());it[16]=((if(paused)1 else 0) or (if(wheel)2 else 0)).toByte();if(bearing!=null&&bearing.isFinite()){val deg=((bearing%360+360)%360).toInt();ByteBuffer.wrap(it).order(ByteOrder.LITTLE_ENDIAN).putShort(17,deg.toShort());it[19]=1}} }
    /** Route preview: endpoint-preserving simplification to at most 128 real polyline vertices. */
    fun route(seq:Int,points:List<Pair<Double,Double>>):List<ByteArray>{
        if(points.size<2 || points.any{!it.first.isFinite()||!it.second.isFinite()||it.first !in -85.0..85.0||it.second !in -180.0..180.0}) return listOf(packet(8,seq))
        // Greedily keep the vertex with greatest deviation from each selected segment.
        val keep=java.util.TreeSet<Int>().apply{add(0);add(points.lastIndex)}
        data class Split(val index:Int,val error:Double,val a:Int,val b:Int)
        val work=java.util.PriorityQueue<Split>(compareByDescending{it.error})
        fun split(a:Int,b:Int){if(b-a<2)return;val p=points[a];val q=points[b];val scale=kotlin.math.cos(Math.toRadians((p.first+q.first)/2));val dx=(q.second-p.second)*scale;val dy=q.first-p.first;val norm=dx*dx+dy*dy;var best=-1;var err=-1.0
            for(i in a+1 until b){val x=(points[i].second-p.second)*scale;val y=points[i].first-p.first;val t=if(norm>0)((x*dx+y*dy)/norm).coerceIn(0.0,1.0) else 0.0;val e=(x-t*dx)*(x-t*dx)+(y-t*dy)*(y-t*dy);if(e>err){err=e;best=i}}
            if(best>=0)work.add(Split(best,err,a,b))
        }
        split(0,points.lastIndex)
        while(keep.size<128&&work.isNotEmpty()){val z=work.remove();if(z.error<1e-12)break;keep.add(z.index);split(z.a,z.index);split(z.index,z.b)}
        val selected=keep.map{points[it]};val count=(selected.size+1)/2
        fun put24(p:ByteArray,at:Int,v:Int){for(i in 0..2)p[at+i]=(v shr (8*i)).toByte()}
        return (0 until count).map{i->packet(8,seq,i,count).also{p->val chunk=selected.drop(i*2).take(2);p[5]=chunk.size.toByte();chunk.forEachIndexed{j,pt->put24(p,6+j*6,kotlin.math.round(pt.first*40000).toInt());put24(p,9+j*6,kotlin.math.round(pt.second*40000).toInt())}}}
    }
}
