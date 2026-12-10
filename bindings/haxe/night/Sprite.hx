package night;

@:native("night::Sprite")
@:include("night/night.hpp", true)
extern class Sprite {
    public function new():Void;
    public function load(assetPath:String):Bool;
    public function setPosition(x:Float, y:Float):Void;
    public function draw():Void;
}
