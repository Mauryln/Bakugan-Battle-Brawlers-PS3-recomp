#pragma once

namespace player {

class ExitDialog {
public:
    enum Selection { Closed, Cancel, Exit };
    enum Button : unsigned { Back = 1, Escape = 2, Accept = 4, Left = 8, Right = 16 };

    // Returns true while the host owns the input, including the closing press.
    bool step(bool focused, bool interactive, bool pc_controls, unsigned held, bool& close_window) {
        close_window = false;
        const bool available = focused && interactive;
        const unsigned pressed = available && was_available_ ? held & ~previous_ : 0;
        was_available_ = available;
        previous_ = held;

        if (!available) {
            selection_ = Closed;
        } else if (selection_ != Closed) {
            if ((pressed & (Back | Escape)) || (pressed & Accept)) {
                close_window = !(pressed & (Back | Escape)) && selection_ == Exit;
                selection_ = Closed;
            } else if (pressed & Left) {
                selection_ = Cancel;
            } else if (pressed & Right) {
                selection_ = Exit;
            }
        } else if (!consuming_ && (pressed & (pc_controls ? Back : Back | Escape))) {
            selection_ = Cancel;
            consuming_ = true;
        }

        const bool consume = consuming_;
        if (focused && selection_ == Closed && !held)
            consuming_ = false;
        return consume;
    }

    Selection selection() const { return selection_; }

private:
    Selection selection_ = Closed;
    unsigned previous_ = 0;
    bool was_available_ = false;
    bool consuming_ = false;
};

} // namespace player
