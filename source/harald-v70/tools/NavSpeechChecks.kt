import com.visteon.connect.NavigationPromptPlanner
import com.visteon.connect.NavigationSpeech
import com.visteon.connect.domain.model.*
import com.visteon.connect.core.protocol.*
fun main(){
 val p=NavigationPromptPlanner()
 fun snap(d:Long,id:Int=1,state:NavigationState=NavigationState.ACTIVE,text:String="Turn left")=NavigationSnapshot(state,ProviderManeuver.TURN_LEFT,d,1000,60,text,capturedAtElapsedMs=1000,source=NavigationSource.VALHALLA,nextTurnIndex=id)
 check(p.update(snap(500),1000)==null)
 check(p.update(snap(280),1000)=="In 280 meters, turn left")
 check(p.update(snap(200),1000)==null)
 check(p.update(snap(90),1000)==null)
 check(p.update(snap(48),1000)=="In 48 meters, turn left")
 check(p.update(snap(20),1000)==null)
 check(p.update(snap(51),1000)==null)
 check(p.update(snap(20,text="Turn left onto Main Road"),1000)==null)
 check(p.update(snap(20,2),1000)=="In 20 meters, turn left")
 check(p.update(snap(20,1),1000)==null)
 check(p.update(snap(20,3),4000)==null)
 check(p.update(snap(0,3,NavigationState.ARRIVED),1000)=="You have arrived.")
 check(p.update(snap(0,3,NavigationState.ARRIVED),1000)==null)
 p.reset();check(p.update(snap(100),1000)=="In 100 meters, turn left")
 NavigationSpeech.offer("Turn right",60,1000);check(NavigationSpeech.take(7000)==null)
 println("V64 navigation prompt tests passed")
}
