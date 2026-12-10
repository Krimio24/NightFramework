package night;

@:include("night/night_haxe.hpp", true)
extern class Native {
    @:native("night_haxe::init")
    public static function init(title:String, assetsPak:String, windowStyle:Int):Bool;

    @:native("night_haxe::set_window_style")
    public static function setWindowStyle(style:Int):Bool;

    @:native("night_haxe::get_window_style")
    public static function getWindowStyle():Int;

    @:native("night_haxe::poll_events")
    public static function pollEvents():Bool;

    @:native("night_haxe::begin_frame")
    public static function beginFrame():Void;

    @:native("night_haxe::end_frame")
    public static function endFrame():Void;

    @:native("night_haxe::shutdown")
    public static function shutdown():Void;

    @:native("night_haxe::clear")
    public static function clear(red:Int, green:Int, blue:Int, alpha:Int):Void;

    @:native("night_haxe::set_theme")
    public static function setTheme(theme:Int):Void;

    @:native("night_haxe::snackbar")
    public static function snackbar(title:String, message:String, duration:Float):Void;
}
