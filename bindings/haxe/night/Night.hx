package night;

class Night {
    public static inline var MATERIAL_YOU:Int = 0;
    public static inline var MATERIAL_EXPRESSIVE:Int = 1;
    public static inline var LIQUID_GLASS:Int = 2;
    public static inline var WINDOW_NATIVE:Int = 0;
    public static inline var WINDOW_LIQUID_GLASS:Int = 1;

    public static function init(
        title:String,
        assetsPak:String = "assets.pak",
        windowStyle:Int = WINDOW_NATIVE
    ):Bool {
        return Native.init(title, assetsPak, windowStyle);
    }

    public static inline function setWindowStyle(style:Int):Bool {
        return Native.setWindowStyle(style);
    }

    public static inline function getWindowStyle():Int {
        return Native.getWindowStyle();
    }

    public static inline function pollEvents():Bool {
        return Native.pollEvents();
    }

    public static inline function beginFrame():Void {
        Native.beginFrame();
    }

    public static inline function endFrame():Void {
        Native.endFrame();
    }

    public static inline function shutdown():Void {
        Native.shutdown();
    }
}
