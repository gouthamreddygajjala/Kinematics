"""Lightweight rosbridge_suite v2 compatible WebSocket bridge node for ROS 2 Humble.

Supports standard rosbridge JSON protocol (`advertise`, `subscribe`, `publish`,
`unsubscribe`, `unadvertise`) over ws://host:9090 for `std_msgs/String`,
`std_msgs/Empty`, `sensor_msgs/JointState`, and `geometry_msgs/PoseStamped`.
"""

from __future__ import annotations

import asyncio
import importlib
import json
import threading
from typing import Any

import rclpy
from rclpy.node import Node
import websockets


def _import_msg_type(ros_type: str) -> Any:
    """Resolve 'pkg/msg/Type' or 'pkg/Type' to ROS 2 message class."""
    parts = ros_type.split("/")
    if len(parts) == 2:
        pkg, name = parts
    elif len(parts) == 3 and parts[1] == "msg":
        pkg, _, name = parts
    else:
        raise ValueError(f"Unsupported ROS message type: {ros_type}")
    mod = importlib.import_module(f"{pkg}.msg")
    return getattr(mod, name)


def _msg_to_dict(msg: Any) -> Any:
    """Recursively convert a ROS 2 message to a JSON-serializable dict."""
    if hasattr(msg, "get_fields_and_field_types"):
        out: dict[str, Any] = {}
        for field in msg.get_fields_and_field_types():
            out[field] = _msg_to_dict(getattr(msg, field))
        return out
    if isinstance(msg, (list, tuple)):
        return [_msg_to_dict(v) for v in msg]
    if hasattr(msg, "tolist"):
        return msg.tolist()
    return msg


def _fill_msg_from_dict(msg: Any, data: dict[str, Any]) -> None:
    """Populate a ROS 2 message instance from a dict."""
    for key, val in data.items():
        if not hasattr(msg, key):
            continue
        attr = getattr(msg, key)
        if hasattr(attr, "get_fields_and_field_types") and isinstance(val, dict):
            _fill_msg_from_dict(attr, val)
        else:
            setattr(msg, key, val)


class RosbridgeWSNode(Node):
    """ROS 2 Humble node exposing topics over the rosbridge v2 WebSocket protocol."""

    def __init__(self) -> None:
        super().__init__("rosbridge_ws_node")
        self.declare_parameter("port", 9090)
        self.declare_parameter("host", "0.0.0.0")
        self._port = int(self.get_parameter("port").get_parameter_value().integer_value)
        self._host = self.get_parameter("host").get_parameter_value().string_value

        self._lock = threading.Lock()
        self._ros_pubs: dict[str, tuple[Any, Any]] = {}
        self._ros_subs: dict[str, Any] = {}
        self._topic_clients: dict[str, set[Any]] = {}
        self._loop: asyncio.AbstractEventLoop | None = None

        self._ws_thread = threading.Thread(target=self._run_ws_loop, daemon=True)
        self._ws_thread.start()
        self.get_logger().info(f"rosbridge_ws_node listening on ws://{self._host}:{self._port}")

    def _run_ws_loop(self) -> None:
        self._loop = asyncio.new_event_loop()
        asyncio.set_event_loop(self._loop)

        async def _serve() -> None:
            async with websockets.serve(self._handle_client, self._host, self._port):
                await asyncio.Future()

        self._loop.run_until_complete(_serve())

    async def _handle_client(self, ws: Any) -> None:
        subscribed_topics: set[str] = set()
        try:
            async for raw in ws:
                try:
                    pkt = json.loads(raw)
                except Exception:
                    continue
                op = pkt.get("op")
                topic = pkt.get("topic", "")

                if op == "advertise" and topic:
                    msg_type = pkt.get("type", "std_msgs/String")
                    self._ensure_publisher(topic, msg_type)

                elif op == "publish" and topic:
                    msg_type = pkt.get("type", "std_msgs/String")
                    pub, cls = self._ensure_publisher(topic, msg_type)
                    ros_msg = cls()
                    if isinstance(pkt.get("msg"), dict):
                        _fill_msg_from_dict(ros_msg, pkt["msg"])
                    pub.publish(ros_msg)

                elif op == "subscribe" and topic:
                    msg_type = pkt.get("type", "std_msgs/String")
                    self._ensure_subscription(topic, msg_type)
                    with self._lock:
                        self._topic_clients.setdefault(topic, set()).add(ws)
                    subscribed_topics.add(topic)

                elif op == "unsubscribe" and topic:
                    with self._lock:
                        self._topic_clients.get(topic, set()).discard(ws)
                    subscribed_topics.discard(topic)
        except websockets.ConnectionClosed:
            pass
        finally:
            with self._lock:
                for topic in subscribed_topics:
                    self._topic_clients.get(topic, set()).discard(ws)

    def _ensure_publisher(self, topic: str, msg_type: str) -> tuple[Any, Any]:
        with self._lock:
            if topic not in self._ros_pubs:
                cls = _import_msg_type(msg_type)
                pub = self.create_publisher(cls, topic, 10)
                self._ros_pubs[topic] = (pub, cls)
            return self._ros_pubs[topic]

    def _ensure_subscription(self, topic: str, msg_type: str) -> None:
        with self._lock:
            if topic in self._ros_subs:
                return
            cls = _import_msg_type(msg_type)

            def _cb(msg: Any) -> None:
                payload = json.dumps({"op": "publish", "topic": topic, "msg": _msg_to_dict(msg)})
                with self._lock:
                    clients = list(self._topic_clients.get(topic, set()))
                if clients and self._loop is not None:
                    for client in clients:
                        asyncio.run_coroutine_threadsafe(client.send(payload), self._loop)

            sub = self.create_subscription(cls, topic, _cb, 10)
            self._ros_subs[topic] = sub


def main(args: list[str] | None = None) -> None:
    rclpy.init(args=args)
    node = RosbridgeWSNode()
    try:
        rclpy.spin(node)
    except KeyboardInterrupt:
        pass
    finally:
        node.destroy_node()
        if rclpy.ok():
            rclpy.shutdown()


if __name__ == "__main__":
    main()
