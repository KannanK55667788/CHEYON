package android.content
open class Context {
    companion object { const val MODE_PRIVATE=0 }
    fun getSharedPreferences(name:String, mode:Int):Any=error("not used in test")
}
