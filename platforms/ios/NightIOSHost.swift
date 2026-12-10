import QuartzCore
import UIKit
import Darwin

public protocol NightIOSGame: AnyObject {
    func start()
    func update(deltaSeconds: Float)
    func render()
    func stop()
}

public extension NightIOSGame {
    func start() {}
    func stop() {}
}

private final class NightMetalView: UIView {
    var onTouch: ((UITouch, Bool) -> Void)?

    override class var layerClass: AnyClass {
        CAMetalLayer.self
    }

    override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent?) {
        if let touch = touches.first { onTouch?(touch, true) }
        super.touchesBegan(touches, with: event)
    }

    override func touchesMoved(_ touches: Set<UITouch>, with event: UIEvent?) {
        if let touch = touches.first { onTouch?(touch, true) }
        super.touchesMoved(touches, with: event)
    }

    override func touchesEnded(_ touches: Set<UITouch>, with event: UIEvent?) {
        if let touch = touches.first { onTouch?(touch, false) }
        super.touchesEnded(touches, with: event)
    }

    override func touchesCancelled(_ touches: Set<UITouch>, with event: UIEvent?) {
        if let touch = touches.first { onTouch?(touch, false) }
        super.touchesCancelled(touches, with: event)
    }
}

public final class NightIOSHostController: UIViewController {
    private let game: NightIOSGame
    private var displayLink: CADisplayLink?
    private var engineReady = false
    private var assetPackPath: UnsafeMutablePointer<CChar>?
    private var primaryTouchIdentifier: Int32?

    public init(game: NightIOSGame) {
        self.game = game
        super.init(nibName: nil, bundle: nil)
    }

    required init?(coder: NSCoder) {
        fatalError("Use init(game:) to create the Night host.")
    }

    public override func loadView() {
        let metalView = NightMetalView()
        metalView.backgroundColor = .black
        metalView.isMultipleTouchEnabled = true
        metalView.onTouch = { [weak self] touch, down in
            self?.updateTouch(touch, down: down)
        }
        view = metalView
    }

    public override func viewDidLoad() {
        super.viewDidLoad()
        guard let metalLayer = view.layer as? CAMetalLayer else {
            showError("NightFramework requires a CAMetalLayer.")
            return
        }
        night_apple_attach_metal_layer(Unmanaged.passUnretained(metalLayer).toOpaque())
    }

    public override func viewWillAppear(_ animated: Bool) {
        super.viewWillAppear(animated)
        guard !engineReady else { return }
        var config = night_default_config()
        let scale = view.window?.screen.scale ?? UIScreen.main.scale
        config.width = Int32(view.bounds.width * scale)
        config.height = Int32(view.bounds.height * scale)
        config.title = nil
        config.system_ui_theme = NIGHT_THEME_LIQUID_GLASS
        config.window_style = NIGHT_WINDOW_STYLE_LIQUID_GLASS
        if let path = Bundle.main.path(forResource: "assets", ofType: "pak") {
            assetPackPath = strdup(path)
        }
        config.assetsPak = assetPackPath
        guard night_init(&config) else {
            if let assetPackPath {
                free(assetPackPath)
                self.assetPackPath = nil
            }
            showError("NightFramework could not initialize Metal.")
            return
        }
        engineReady = true
        game.start()
        let link = CADisplayLink(target: self, selector: #selector(renderFrame))
        link.add(to: .main, forMode: .common)
        displayLink = link
    }

    public override func viewDidLayoutSubviews() {
        super.viewDidLayoutSubviews()
        guard engineReady, let metalLayer = view.layer as? CAMetalLayer else {
            return
        }
        let scale = view.window?.screen.scale ?? UIScreen.main.scale
        let width = Int32(view.bounds.width * scale)
        let height = Int32(view.bounds.height * scale)
        metalLayer.frame = view.bounds
        metalLayer.contentsScale = scale
        metalLayer.drawableSize = CGSize(width: Int(width), height: Int(height))
        night_apple_resize(width, height)
    }

    public override func viewWillDisappear(_ animated: Bool) {
        super.viewWillDisappear(animated)
        displayLink?.invalidate()
        displayLink = nil
        if engineReady {
            stopEngine()
        }
    }

    @objc private func renderFrame() {
        guard engineReady else { return }
        guard night_poll_events() else {
            stopEngine()
            displayLink?.invalidate()
            displayLink = nil
            return
        }
        game.update(deltaSeconds: night_get_delta_time())
        night_begin_frame()
        game.render()
        night_end_frame()
    }

    private func stopEngine() {
        game.stop()
        night_shutdown()
        if let assetPackPath {
            free(assetPackPath)
            self.assetPackPath = nil
        }
        engineReady = false
    }

    private func updateTouch(_ touch: UITouch?, down: Bool) {
        guard let touch = touch else { return }
        let point = touch.location(in: view)
        let scale = view.window?.screen.scale ?? UIScreen.main.scale
        let identifier = Int32(truncatingIfNeeded: ObjectIdentifier(touch).hashValue)
        let x = Float(point.x * scale)
        let y = Float(point.y * scale)
        night_apple_touch_id(identifier, x, y, down)
        if down && primaryTouchIdentifier == nil {
            primaryTouchIdentifier = identifier
        }
        if primaryTouchIdentifier == identifier {
            night_apple_touch(x, y, down)
            if !down { primaryTouchIdentifier = nil }
        }
    }

    private func showError(_ message: String) {
        let label = UILabel()
        label.text = message
        label.textColor = .white
        label.numberOfLines = 0
        label.textAlignment = .center
        label.frame = view.bounds.insetBy(dx: 24, dy: 24)
        label.autoresizingMask = [.flexibleWidth, .flexibleHeight]
        view.addSubview(label)
    }
}
