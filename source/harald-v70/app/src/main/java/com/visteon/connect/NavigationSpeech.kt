package com.visteon.connect

import com.visteon.connect.domain.model.NavigationSnapshot
import com.visteon.connect.core.protocol.NavigationState

/** Single-slot queue, no stale backlog. Caller supplies monotonic timestamps. */
object NavigationSpeech {
    data class Prompt(val text:String,val volume:Int,val expires:Long,val generation:Long)
    @Volatile private var pending:Prompt?=null
    @Volatile private var generation=0L
    @Synchronized fun offer(text:String,volume:Int,now:Long){pending=Prompt(text,volume,now+5000,generation)}
    @Synchronized fun clear(){pending=null;generation++}
    fun valid(p:Prompt,now:Long)=p.generation==generation&&p.expires>=now
    @Synchronized fun waiting(now:Long):Boolean {if(pending?.expires?.let{it<now}==true)pending=null;return pending!=null}
    @Synchronized fun take(now:Long):Prompt? {val p=pending;pending=null;return p?.takeIf{it.expires>=now}}
}

class NavigationPromptPlanner {
    private var turn:Int?=null
    private var arrivalSpoken=false
    private var stage=0
    fun reset(){turn=null;stage=0;arrivalSpoken=false}
    fun update(n:NavigationSnapshot?,now:Long):String? {
        if(n==null||now-n.capturedAtElapsedMs !in 0L..2500L)return null
        if(n.state!=NavigationState.ACTIVE&&n.state!=NavigationState.ARRIVED)return null
        val instruction=n.instruction.trim().take(180)
        if(instruction.isBlank())return null
        if(n.state==NavigationState.ARRIVED){
            if(arrivalSpoken)return null
            arrivalSpoken=true;NavigationSpeech.clear();return "You have arrived."
        }
        if(arrivalSpoken)return null
        val key=n.nextTurnIndex
        // Route progress is monotonic; ignore stale earlier maneuvers.
        if(turn!=null && key<turn!!)return null
        if(key!=turn){turn=key;stage=0;NavigationSpeech.clear()}
        val d=n.distanceToNextTurnM
        val next=when {d in 1..50->2;d in 51..300->1;else->0}
        if(next<=stage)return null
        stage=next
        return "In ${d} meters, ${instruction.replaceFirstChar { it.lowercase() }}"
    }
}
