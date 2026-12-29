// Where things are on the desktop, for Clippie to draw at. It runs on XWayland, which
// can count pixels in another way, so each place is told within its monitor.
export class Desktop {
    constructor(send) {
        this._send = send;
        this._focus = 0;
        this._fullscreen = global.display.connect('in-fullscreen-changed', () => this._tellFullscreen());
        this._tellFullscreen();
        this._workAreas = global.display.connect('workareas-changed', () => this._tellWorkAreas());
        this._tellWorkAreas();
    }

    destroy() {
        this.watchFocus(false);
        global.display.disconnect(this._workAreas);
        global.display.disconnect(this._fullscreen);
    }

    // Tells once the user goes to another window.
    watchFocus(watch) {
        if (this._focus)
            global.display.disconnect(this._focus);
        this._focus = watch ? global.display.connect('notify::focus-window', () => this._send('focus-changed')) : 0;
    }

    activeApp() {
        return global.display.focus_window?.get_wm_class() ?? '';
    }

    activeArea() {
        const window = global.display.focus_window;
        if (!window || window.get_monitor() < 0)
            return null;
        const {x, y, width, height} = window.get_frame_rect();
        return this._place(window.get_monitor(), [x, y, width, height]);
    }

    draggedArea(from, to) {
        const corner = [Math.min(from.x, to.x), Math.min(from.y, to.y)];
        const size = [Math.abs(from.x - to.x), Math.abs(from.y - to.y)];
        return this._place(global.display.get_current_monitor(), [...corner, ...size]);
    }

    _place(monitor, [x, y, width, height]) {
        const screen = global.display.get_monitor_geometry(monitor);
        const area = [screen.width, screen.height, x - screen.x, y - screen.y, width, height];
        return {monitor: this._connector(monitor), area: area.map(Math.round)};
    }

    // Its name, such as "DP-1", which XWayland uses as well.
    _connector(monitor) {
        const monitors = global.backend.get_monitor_manager().get_logical_monitors();
        const found = monitors.find(candidate => candidate.get_number() === monitor);
        return found?.get_monitors()[0]?.get_connector() ?? '';
    }

    // What the panel and the dock leave free, where the bar goes.
    _tellWorkAreas() {
        const workspace = global.workspace_manager.get_active_workspace();
        for (let monitor = 0; monitor < global.display.get_n_monitors(); ++monitor) {
            const {x, y, width, height} = workspace.get_work_area_for_monitor(monitor);
            this._send('work-area', '', this._place(monitor, [x, y, width, height]));
        }
    }

    // Clippie's bar makes way for an app that fills the screen.
    _tellFullscreen() {
        const filled = [];
        for (let monitor = 0; monitor < global.display.get_n_monitors(); ++monitor) {
            if (global.display.get_monitor_in_fullscreen(monitor))
                filled.push(this._connector(monitor));
        }
        this._send('fullscreen', filled.join(' '));
    }
}
