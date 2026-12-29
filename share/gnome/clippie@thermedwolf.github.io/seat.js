// The keyboards and pointers of this session.
export function seat() {
    return global.stage.context.get_backend().get_default_seat();
}
