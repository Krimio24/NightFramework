package night;

class AppLayer {
    public static inline function clear(red:Int, green:Int, blue:Int, alpha:Int):Void {
        Native.clear(red, green, blue, alpha);
    }

    public static inline function add(sprite:Sprite):Void {
        sprite.draw();
    }
}
