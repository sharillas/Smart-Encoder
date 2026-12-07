"""Smart Encoder - conversor de video para NotchLC (.mov) + audio .wav separado."""

APP_NAME = "Smart Encoder"
APP_VERSION = "1.0.0"
APP_PUBLISHER = "Smart Encoder"

# Extensoes de video suportadas na deteccao / drag-and-drop.
VIDEO_EXTS = {
    ".mov", ".mp4", ".m4v", ".mkv", ".avi", ".wmv", ".flv", ".webm",
    ".mpg", ".mpeg", ".mts", ".m2ts", ".ts", ".mxf", ".dv", ".3gp",
    ".ogv", ".vob", ".r3d", ".braw", ".prores", ".dnxhd",
}

__all__ = ["APP_NAME", "APP_VERSION", "APP_PUBLISHER", "VIDEO_EXTS"]
