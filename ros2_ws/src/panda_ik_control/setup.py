from glob import glob
import os
from setuptools import find_packages, setup

package_name = "panda_ik_control"

setup(
    name=package_name,
    version="0.1.0",
    packages=find_packages(exclude=["test"]),
    data_files=[
        ("share/ament_index/resource_index/packages", ["resource/" + package_name]),
        ("share/" + package_name, ["package.xml"]),
        (os.path.join("share", package_name, "launch"), glob("launch/*.launch.py")),
    ],
    install_requires=["setuptools"],
    zip_safe=True,
    maintainer="Developer",
    maintainer_email="dev@example.com",
    description="ROS 2 Humble bridge and MuJoCo simulation nodes for Franka Panda IK benchmarking.",
    license="MIT",
    entry_points={
        "console_scripts": [
            "mujoco_sim_node = panda_ik_control.mujoco_sim_node:main",
            "ik_bridge_node = panda_ik_control.ik_bridge_node:main",
            "rosbridge_ws_node = panda_ik_control.rosbridge_ws_node:main",
        ],
    },
)
