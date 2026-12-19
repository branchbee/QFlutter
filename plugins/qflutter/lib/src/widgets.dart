import 'dart:async';

import 'package:flutter/gestures.dart' show kPrimaryButton;
import 'package:material_ui/material_ui.dart';

import 'facade.dart';
import 'window.dart';

/// A region that drags the native window when pressed (and optionally toggles
/// maximize on double-tap). Wrap your self-drawn title bar content with this.
///
/// Uses the OS interactive move loop, so dragging stays smooth and snaps to
/// screen edges just like a native title bar.
///
/// Listens to raw pointer events instead of using a gesture recognizer on
/// purpose: the native move/size loop takes the mouse away from Flutter, and
/// if a release is ever swallowed (the window is deactivated mid-drag, sent to
/// the background and back, cancelled by the system, ...) a recognizer can be
/// left waiting for a pointer-up forever and silently ignore every later drag.
/// Raw pointer-down events are hit-tested and delivered fresh for each press,
/// so the title bar keeps working no matter what happened to earlier gestures.
class DragToMoveArea extends StatefulWidget {
  const DragToMoveArea({
    super.key,
    required this.child,
    this.viewId,
    this.doubleTapMaximize = true,
  });

  final Widget child;
  final int? viewId;
  final bool doubleTapMaximize;

  @override
  State<DragToMoveArea> createState() => _DragToMoveAreaState();
}

class _DragToMoveAreaState extends State<DragToMoveArea> {
  static const Duration _doubleTapTimeout = Duration(milliseconds: 500);
  static const double _doubleTapSlop = 8.0;

  Duration? _downTime;
  Offset? _downPosition;
  Duration? _lastTapTime;
  Offset? _lastTapPosition;

  void _handlePointerDown(PointerDownEvent event) {
    if ((event.buttons & kPrimaryButton) == 0) return;
    final Duration? tapTime = _lastTapTime;
    final Offset? tapPosition = _lastTapPosition;
    if (widget.doubleTapMaximize &&
        tapTime != null &&
        tapPosition != null &&
        event.timeStamp - tapTime <= _doubleTapTimeout &&
        (event.localPosition - tapPosition).distance <= _doubleTapSlop) {
      // Second press of a double click: maximize/restore instead of dragging.
      _resetTaps();
      unawaited(
        QFlutter.window.toggleMaximize(viewId: widget.viewId).then<void>(
              (_) {},
              onError: (Object _) {},
            ),
      );
      return;
    }
    _resetTaps();
    _downTime = event.timeStamp;
    _downPosition = event.localPosition;
    unawaited(
      QFlutter.window
          .startSystemMove(viewId: widget.viewId)
          .catchError((Object _) {}),
    );
  }

  void _handlePointerUp(PointerUpEvent event) {
    final Duration? downTime = _downTime;
    final Offset? downPosition = _downPosition;
    _downTime = null;
    _downPosition = null;
    if (downTime == null || downPosition == null) return;
    // Only a short press that stayed put can be the first half of a double
    // click; a drag that moved the window must not arm one.
    final bool isTap = event.timeStamp - downTime <= _doubleTapTimeout &&
        (event.localPosition - downPosition).distance <= _doubleTapSlop;
    if (isTap) {
      _lastTapTime = event.timeStamp;
      _lastTapPosition = downPosition;
    }
  }

  void _handlePointerCancel(PointerCancelEvent event) {
    _downTime = null;
    _downPosition = null;
    _resetTaps();
  }

  void _resetTaps() {
    _lastTapTime = null;
    _lastTapPosition = null;
  }

  @override
  Widget build(BuildContext context) {
    return Listener(
      behavior: HitTestBehavior.opaque,
      onPointerDown: _handlePointerDown,
      onPointerUp: _handlePointerUp,
      onPointerCancel: _handlePointerCancel,
      child: widget.child,
    );
  }
}

/// Minimize / maximize-restore / close buttons for a self-drawn title bar.
///
/// Subscribes to [WindowApi.onWindowState] to keep the maximize/restore icon in
/// sync with OS-driven changes (e.g. double-clicking the drag area or snapping).
class WindowControlButtons extends StatefulWidget {
  const WindowControlButtons({
    super.key,
    this.viewId,
    this.iconColor,
    this.closeHoverColor = const Color(0xFFE81123),
    this.buttonWidth = 46,
    this.buttonHeight = 32,
    this.onClose,
  });

  final int? viewId;
  final Color? iconColor;
  final Color closeHoverColor;
  final double buttonWidth;
  final double buttonHeight;

  /// Overrides the default close behaviour (which calls
  /// [WindowApi.closeWindow] for secondary views). Useful for the main window
  /// where closing should quit the app instead.
  final VoidCallback? onClose;

  @override
  State<WindowControlButtons> createState() => _WindowControlButtonsState();
}

class _WindowControlButtonsState extends State<WindowControlButtons> {
  StreamSubscription<WindowState>? _sub;
  bool _maximized = false;

  int get _targetViewId => widget.viewId ?? 0;

  @override
  void initState() {
    super.initState();
    _sub = QFlutter.window.onWindowState
        .where((s) => s.viewId == _targetViewId)
        .listen((s) {
      if (mounted && s.maximized != _maximized) {
        setState(() => _maximized = s.maximized);
      }
    });
    QFlutter.window.getWindowState(viewId: widget.viewId).then((s) {
      if (mounted) setState(() => _maximized = s.maximized);
    }).catchError((Object _) {});
  }

  @override
  void dispose() {
    _sub?.cancel();
    super.dispose();
  }

  void _close() {
    if (widget.onClose != null) {
      widget.onClose!();
    } else {
      QFlutter.window.closeWindow(_targetViewId);
    }
  }

  @override
  Widget build(BuildContext context) {
    final color = widget.iconColor ?? Theme.of(context).colorScheme.onSurface;
    return Row(
      mainAxisSize: MainAxisSize.min,
      children: [
        _CaptionButton(
          icon: Icons.minimize,
          color: color,
          width: widget.buttonWidth,
          height: widget.buttonHeight,
          onTap: () => QFlutter.window.minimize(viewId: widget.viewId),
        ),
        _CaptionButton(
          icon: _maximized ? Icons.filter_none : Icons.crop_square,
          color: color,
          width: widget.buttonWidth,
          height: widget.buttonHeight,
          onTap: () => QFlutter.window.toggleMaximize(viewId: widget.viewId),
        ),
        _CaptionButton(
          icon: Icons.close,
          color: color,
          hoverColor: widget.closeHoverColor,
          hoverIconColor: Colors.white,
          width: widget.buttonWidth,
          height: widget.buttonHeight,
          onTap: _close,
        ),
      ],
    );
  }
}

class _CaptionButton extends StatefulWidget {
  const _CaptionButton({
    required this.icon,
    required this.color,
    required this.width,
    required this.height,
    required this.onTap,
    this.hoverColor,
    this.hoverIconColor,
  });

  final IconData icon;
  final Color color;
  final double width;
  final double height;
  final VoidCallback onTap;
  final Color? hoverColor;
  final Color? hoverIconColor;

  @override
  State<_CaptionButton> createState() => _CaptionButtonState();
}

class _CaptionButtonState extends State<_CaptionButton> {
  bool _hover = false;

  @override
  Widget build(BuildContext context) {
    final hoverColor = widget.hoverColor ?? Theme.of(context).hoverColor;
    final iconColor = _hover && widget.hoverIconColor != null
        ? widget.hoverIconColor!
        : widget.color;
    return MouseRegion(
      onEnter: (_) => setState(() => _hover = true),
      onExit: (_) => setState(() => _hover = false),
      child: GestureDetector(
        behavior: HitTestBehavior.opaque,
        onTap: widget.onTap,
        child: Container(
          width: widget.width,
          height: widget.height,
          color: _hover ? hoverColor : Colors.transparent,
          alignment: Alignment.center,
          child: Icon(widget.icon, size: 16, color: iconColor),
        ),
      ),
    );
  }
}

/// A complete self-drawn title bar: a draggable [title]/[leading] area followed
/// by [WindowControlButtons]. Place it at the top of a frameless window.
class WindowTitleBar extends StatelessWidget {
  const WindowTitleBar({
    super.key,
    this.viewId,
    this.title,
    this.leading,
    this.height = 40,
    this.backgroundColor,
    this.iconColor,
    this.onClose,
  });

  final int? viewId;
  final Widget? title;
  final Widget? leading;
  final double height;
  final Color? backgroundColor;
  final Color? iconColor;
  final VoidCallback? onClose;

  @override
  Widget build(BuildContext context) {
    return Container(
      height: height,
      color: backgroundColor,
      child: Row(
        children: [
          if (leading != null) leading!,
          Expanded(
            child: DragToMoveArea(
              viewId: viewId,
              child: Align(
                alignment: Alignment.centerLeft,
                child: Padding(
                  padding: const EdgeInsets.symmetric(horizontal: 12),
                  child: title ?? const SizedBox.shrink(),
                ),
              ),
            ),
          ),
          WindowControlButtons(
            viewId: viewId,
            iconColor: iconColor,
            buttonHeight: height,
            onClose: onClose,
          ),
        ],
      ),
    );
  }
}

/// Wraps [child] with eight invisible edge/corner handles that start a native
/// interactive resize. Use around the body of a frameless window so it can be
/// resized from any edge like a normal desktop window.
class WindowResizeBorder extends StatelessWidget {
  const WindowResizeBorder({
    super.key,
    required this.child,
    this.viewId,
    this.thickness = 6,
    this.enabled = true,
  });

  final Widget child;
  final int? viewId;
  final double thickness;
  final bool enabled;

  void _resize(WindowEdge edge) {
    unawaited(
      QFlutter.window
          .startSystemResize(edge, viewId: viewId)
          .catchError((Object _) {}),
    );
  }

  @override
  Widget build(BuildContext context) {
    if (!enabled) return child;
    final t = thickness;
    return Stack(
      children: [
        child,
        // Corners first (higher priority), then edges.
        _handle(SystemMouseCursors.resizeUpLeft, WindowEdge.topLeft,
            left: 0, top: 0, width: t, height: t),
        _handle(SystemMouseCursors.resizeUpRight, WindowEdge.topRight,
            right: 0, top: 0, width: t, height: t),
        _handle(SystemMouseCursors.resizeDownLeft, WindowEdge.bottomLeft,
            left: 0, bottom: 0, width: t, height: t),
        _handle(SystemMouseCursors.resizeDownRight, WindowEdge.bottomRight,
            right: 0, bottom: 0, width: t, height: t),
        _handle(SystemMouseCursors.resizeUpDown, WindowEdge.top,
            left: t, right: t, top: 0, height: t),
        _handle(SystemMouseCursors.resizeUpDown, WindowEdge.bottom,
            left: t, right: t, bottom: 0, height: t),
        _handle(SystemMouseCursors.resizeLeftRight, WindowEdge.left,
            top: t, bottom: t, left: 0, width: t),
        _handle(SystemMouseCursors.resizeLeftRight, WindowEdge.right,
            top: t, bottom: t, right: 0, width: t),
      ],
    );
  }

  Widget _handle(
    MouseCursor cursor,
    WindowEdge edge, {
    double? left,
    double? right,
    double? top,
    double? bottom,
    double? width,
    double? height,
  }) {
    return Positioned(
      left: left,
      right: right,
      top: top,
      bottom: bottom,
      width: width,
      height: height,
      child: MouseRegion(
        cursor: cursor,
        child: Listener(
          behavior: HitTestBehavior.opaque,
          onPointerDown: (PointerDownEvent event) {
            if ((event.buttons & kPrimaryButton) != 0) _resize(edge);
          },
        ),
      ),
    );
  }
}