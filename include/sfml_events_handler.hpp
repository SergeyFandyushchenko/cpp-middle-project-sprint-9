#pragma once

#include <SFML/Graphics.hpp>
#include <stdexec/execution.hpp>

#include <cmath>
#include <exception>
#include <stdexcept>
#include <utility>

#include "types_core.hpp"

namespace ex = stdexec;

class SfmlEventHandler {
public:
    using sender_concept = ex::sender_tag;
    using completion_signatures =
        ex::completion_signatures<ex::set_value_t(), ex::set_error_t(std::exception_ptr), ex::set_stopped_t()>;

    template <typename Receiver>
    struct OperationState {
        using operation_state_concept = ex::operation_state_tag;

        Receiver receiver_;
        sf::RenderWindow &window_;
        RenderSettings render_settings_;
        AppState &state_;

        static constexpr float ZOOM_INTERVAL_MS = 100.0f;

        template <typename R>
        explicit OperationState(R &&r, sf::RenderWindow &window, RenderSettings render_settings, AppState &state)
            : receiver_{std::forward<R>(r)}, window_{window}, render_settings_{render_settings}, state_{state} {}

        void start() & noexcept {
            try {
                HandleEvents();
                if (state_.should_exit) {
                    ex::set_stopped(std::move(receiver_));
                    return;
                }
                ex::set_value(std::move(receiver_));
            } catch (...) {
                ex::set_error(std::move(receiver_), std::current_exception());
            }
        }

    private:
        [[nodiscard]] bool ZoomIntervalElapsed() const noexcept {
            return state_.zoom_clock.getElapsedTime().asMilliseconds() >= ZOOM_INTERVAL_MS;
        }

        void HandleEvents() {
            sf::Event event;
            while (window_.pollEvent(event)) {
                switch (event.type) {
                case sf::Event::Closed:
                    state_.should_exit = true;
                    break;
                case sf::Event::KeyPressed:
                    HandleKeyPress(event.key);
                    break;
                case sf::Event::MouseButtonPressed:
                    HandleMousePress(event.mouseButton);
                    break;
                case sf::Event::MouseButtonReleased:
                    HandleMouseRelease(event.mouseButton);
                    break;
                default:
                    break;
                }
            }

            if (!state_.should_exit && ZoomIntervalElapsed()) {
                if (state_.left_mouse_pressed || state_.right_mouse_pressed) {
                    const auto mouse_position = sf::Mouse::getPosition(window_);
                    ZoomToPoint(mouse_position.x, mouse_position.y, state_.left_mouse_pressed);
                } else {
                    HandleAutoZoom();
                }
            }
        }

        void HandleKeyPress(const sf::Event::KeyEvent &key) {
            if (key.code == sf::Keyboard::X) {
                state_.auto_zoom_enabled = !state_.auto_zoom_enabled;
                return;
            }

            if (key.code == sf::Keyboard::C) {
                state_.viewport = AppState::INITIAL_VIEWPORT;
                state_.auto_zoom_enabled = false;
                state_.need_rerender = true;
                state_.zoom_clock.restart();
            }
        }

        void HandleMousePress(const sf::Event::MouseButtonEvent &mouse) {
            if (mouse.button == sf::Mouse::Left) {
                state_.left_mouse_pressed = true;
                if (ZoomIntervalElapsed()) {
                    ZoomToPoint(mouse.x, mouse.y, true);
                }
            } else if (mouse.button == sf::Mouse::Right) {
                state_.right_mouse_pressed = true;
                if (ZoomIntervalElapsed()) {
                    ZoomToPoint(mouse.x, mouse.y, false);
                }
            }
        }

        void HandleMouseRelease(const sf::Event::MouseButtonEvent &mouse) {
            if (mouse.button == sf::Mouse::Left) {
                state_.left_mouse_pressed = false;
            } else if (mouse.button == sf::Mouse::Right) {
                state_.right_mouse_pressed = false;
            }
        }

        void HandleAutoZoom() {
            if (!state_.auto_zoom_enabled || !ZoomIntervalElapsed()) {
                return;
            }
            if (state_.viewport.width() <= 0.0 || state_.viewport.height() <= 0.0) {
                state_.auto_zoom_enabled = false;
                return;
            }

            const auto pixel_x = static_cast<int>(
                ((AppState::AUTO_ZOOM_TARGET_X - state_.viewport.x_min) / state_.viewport.width()) *
                render_settings_.width);
            const auto pixel_y = static_cast<int>(
                ((AppState::AUTO_ZOOM_TARGET_Y - state_.viewport.y_min) / state_.viewport.height()) *
                render_settings_.height);

            ZoomToPoint(pixel_x, pixel_y, true);
        }

        void ZoomToPoint(int pixel_x, int pixel_y, bool zoom_in, double factor = 0.8) {
            if (!ZoomIntervalElapsed()) {
                return;
            }
            if (render_settings_.width == 0 || render_settings_.height == 0 || factor <= 0.0) {
                throw std::invalid_argument{"invalid zoom configuration"};
            }

            const double old_width = state_.viewport.width();
            const double old_height = state_.viewport.height();
            if (old_width <= 0.0 || old_height <= 0.0) {
                throw std::invalid_argument{"viewport dimensions must be greater than zero"};
            }

            const double target_x = state_.viewport.x_min +
                                    (static_cast<double>(pixel_x) / render_settings_.width) * old_width;
            const double target_y = state_.viewport.y_min +
                                    (static_cast<double>(pixel_y) / render_settings_.height) * old_height;

            const double zoom_factor = zoom_in ? factor : (1.0 / factor);
            const double new_width = old_width * zoom_factor;
            const double new_height = old_height * zoom_factor;

            const double new_x_min = target_x - new_width / 2.0;
            const double new_x_max = target_x + new_width / 2.0;
            const double new_y_min = target_y - new_height / 2.0;
            const double new_y_max = target_y + new_height / 2.0;

            if (!std::isfinite(new_x_min) || !std::isfinite(new_x_max) || !std::isfinite(new_y_min) ||
                !std::isfinite(new_y_max) || new_x_min >= new_x_max || new_y_min >= new_y_max) {
                state_.auto_zoom_enabled = false;
                return;
            }

            state_.viewport = ViewPort{new_x_min, new_x_max, new_y_min, new_y_max};
            state_.need_rerender = true;
            state_.zoom_clock.restart();
        }
    };

    sf::RenderWindow &window_;
    RenderSettings render_settings_;
    AppState &state_;

    SfmlEventHandler(sf::RenderWindow &window, RenderSettings render_settings, AppState &state)
        : window_{window}, render_settings_{render_settings}, state_{state} {}

    template <class, class... Env>
    static consteval auto get_completion_signatures() -> completion_signatures {
        return {};
    }

    template <ex::receiver Receiver>
    auto connect(Receiver receiver) const -> OperationState<Receiver> {
        return OperationState<Receiver>{std::move(receiver), window_, render_settings_, state_};
    }
};
