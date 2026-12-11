"""IMX500 MobileNet SSD person selection and a matching MJPEG stream."""
import json
import math
from pathlib import Path
import sys
import time


MODEL = Path("/usr/share/imx500-models/imx500_network_ssd_mobilenetv2_fpnlite_320x320_pp.rpk")
SIZE = (640, 480)


def people_from_outputs(outputs, convert, person_id, normalize=1, xy=False):
    boxes, scores, classes = (tensor[0] for tensor in outputs[:3])
    people = []
    for box, score, category in zip(boxes, scores, classes):
        if not 0.55 <= float(score) <= 1 or category != person_id:
            continue
        coords = [float(value) / normalize for value in box]
        if not all(map(math.isfinite, coords)):
            continue
        if xy:
            coords = [coords[1], coords[0], coords[3], coords[2]]
        left, top, width, height = convert(coords)
        right = min(1, (left + width) / SIZE[0])
        bottom = min(1, (top + height) / SIZE[1])
        left, top = max(0, left / SIZE[0]), max(0, top / SIZE[1])
        if right - left < 0.035 or bottom - top < 0.08:
            continue
        people.append(dict(x=left, y=top, w=right-left, h=bottom-top, score=round(float(score), 3)))
    return people


def aim(box):
    return box["x"] + box["w"] / 2, box["y"] + box["h"] * 0.22


class PersonLock:
    def __init__(self):
        self.target = None
        self.last_seen = 0

    def update(self, people, now):
        if now - self.last_seen > 0.55:
            self.target = None
        if not people:
            return self.target
        if self.target:
            previous = aim(self.target)
            candidate = min(people, key=lambda box: math.dist(previous, aim(box)))
            if math.dist(previous, aim(candidate)) > 0.23:
                return self.target
        else:
            candidate = max(people, key=lambda box: box["w"] * box["h"] * box["score"])
        self.target = candidate
        self.last_seen = now
        return candidate


def stream():
    from picamera2 import Picamera2
    from picamera2.devices import IMX500
    import simplejpeg

    if not MODEL.is_file():
        raise FileNotFoundError("Missing MobileNet SSD model. Install imx500-all on the Pi.")
    sensor = IMX500(str(MODEL))
    settings = sensor.network_intrinsics
    labels = settings.labels if settings else None
    if labels and settings.ignore_dash_labels:
        labels = [label for label in labels if label and label != "-"]
    person_id = labels.index("person") if labels else 0
    normalize = sensor.get_input_size()[1] if settings and settings.bbox_normalization else 1
    xy = bool(settings and settings.bbox_order == "xy")
    lock = PersonLock()
    with Picamera2(sensor.camera_num) as camera:
        config = camera.create_preview_configuration(
            main={"size": SIZE, "format": "RGB888"}, controls={"FrameRate": 12}, buffer_count=4)
        camera.start(config, show_preview=False)
        if settings and settings.preserve_aspect_ratio:
            sensor.set_auto_aspect_ratio()
        while True:
            request = camera.capture_request()
            try:
                metadata = request.get_metadata()
                outputs = sensor.get_outputs(metadata, add_batch=True)
                people = []
                if outputs is not None:
                    people = people_from_outputs(
                        outputs, lambda coords: sensor.convert_inference_coords(coords, metadata, camera),
                        person_id, normalize, xy)
                target = lock.update(people, time.monotonic())
                frame = simplejpeg.encode_jpeg(request.make_array("main"), quality=75,
                                               colorspace="BGR", colorsubsampling="420")
            finally:
                request.release()
            print("BRAINS_TRACK " + json.dumps({"target": target, "inference": outputs is not None}),
                  file=sys.stderr, flush=True)
            sys.stdout.buffer.write(frame)
            sys.stdout.buffer.flush()


if __name__ == "__main__":
    try:
        stream()
    except BrokenPipeError:
        pass
