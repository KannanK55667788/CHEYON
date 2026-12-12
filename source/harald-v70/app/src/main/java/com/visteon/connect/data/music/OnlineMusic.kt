package com.visteon.connect.data.music
import android.net.Uri
import com.visteon.connect.data.navigation.enc
import com.visteon.connect.data.navigation.jsonRequest
suspend fun searchAudius(query:String): List<Track> {
    val key=com.visteon.connect.BuildConfig.AUDIUS_API_KEY
    val auth=if(key.isBlank()) "app_name=Harald" else "api_key=${enc(key)}"
    val data=jsonRequest("https://api.audius.co/v1/tracks/search?query=${enc(query)}&${auth}").getJSONArray("data")
    return (0 until data.length()).mapNotNull { i ->
        val t=data.getJSONObject(i); val id=t.optString("id")
        if(id.isBlank() || !t.optBoolean("is_streamable",false) || (!t.isNull("stream_conditions") && t.optJSONObject("stream_conditions")?.length()!=0)) null else
        Track("audius:$id",Uri.parse("https://api.audius.co/v1/tracks/${enc(id)}/stream?${auth}"),t.optString("title"),t.optJSONObject("user")?.optString("name"),"Audius",t.optLong("duration").takeIf{it>0}?.times(1000),TrackSource.ONLINE)
    }.take(15)
}
