package night;

class SystemUI {
    public static inline function setTheme(theme:Int):Void {
        Native.setTheme(theme);
    }

    public static inline function snackBar(title:String, message:String, duration:Float = 3.0):Void {
        Native.snackbar(title, message, duration);
    }
}
