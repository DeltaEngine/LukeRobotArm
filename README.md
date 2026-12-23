# Luke Robot Arm
Luke is a low cost robot arm for your home, garage, kitchen or workbench to help you out doing simple tasks. It runs on a simple ESP32-S3 chip that is built in and you can control the robot with your phone or laptop using voice, camera, gamepad, controls or AI via the web app. You can also take one of the [Python examples](Examples) or the [firmware](#server) as a starting point to customize Luke to your needs.

The industry had struggled to get low cost automation since the introduction of robotics. Luke helps in solving the problem of automation at an affordable price. Whether you are a hobbyist, a tech enthusiast or a professional, Luke is the solution. It provides you with ready made examples, high level control and even if you are from the geeks, you could go to the low level control.

Find out more at [LukeRobotArm.com](https://lukerobotarm.com) and get yours today!

* [About Luke](#about-luke)
* [Server](#server)
* [Wiki](#wiki)


---

## About Luke
Luke belongs to the scara robot family and has the standard configuration of RPRR. However it can be configured to the RPRRR configuration by replacxing the 1 degree of freedom hand with the 2 degrees of freedom hand adding twist and enabling it to rotate about it's gripping access.  
If you just want to use your Luke Robot Arm, you don't have to download anything, just go to [LukeRobotArm.com](https://lukerobotarm.com) and follow the instructions.

1. Connect to the Luke-<id> wifi the Sign in page should open automatically or open http://192.168.4.1 in your browser, there you can enter your local wifi credentials so the robot can talk to your phone.
2. After you setup the wiki, your phone should go back to your own wifi and you can use https://LukeRobotArm.com to connect to Luke-<id>
3. Once connected you can control the robot with your phone or laptop using voice, camera, a gamepad connected to Luke or your phone or PC, virtual controls or AI.
4. For the first run, make sure the area surrounding the robot is clear. The calibration process will start automatically, each joint will move into its extremes.
5. Once the robot has been calibrated, on each power cycle, the robot arm will go all the way down to recalibrate its 0. Kindly make sure there is nothing under the arm.

## Server
The firmware of the robot is in [Server/Robot](Server/Robot), the one of the vision module in [Server/Camera](Server/Camera). Both are Arduino projects for the ESP32. This is the heart of the robot arm, it is the server that controls the robot arm and communicates with the phone app. It is pretty dumb, low power and can stay on all the time. It just follows the instructions you give it, all the fancy stuff happens on the [LukeRobotArm.com](https://lukerobotarm.com) app, usually launched from a phone (Android or iOS), but can be also used from your laptop or PC (Windows, Mac, Linux) to control Luke.

The code here is under the Apache License 2.0. The parts of others and their licences, one of them the AGPL-3.0, are in [Server/THIRD-PARTY.md](Server/THIRD-PARTY.md).

## Wiki
In the [Wiki page](https://github.com/DeltaEngine/LukeRobotArm/wiki) you can find everything you need to get your Robot running, from getting it out of the box until it executes your commands.
* [Assembly](https://github.com/DeltaEngine/LukeRobotArm/wiki/Assembly)
* [First setup](https://github.com/DeltaEngine/LukeRobotArm/wiki/First-setup)
* [Camera Calibration](https://github.com/DeltaEngine/LukeRobotArm/wiki/Camera-Calibration)
* [Control modes](https://github.com/DeltaEngine/LukeRobotArm/wiki/Control-modes)
* [Swagger API](https://github.com/DeltaEngine/LukeRobotArm/wiki/Swagger-API)
* [Object Detection](https://github.com/DeltaEngine/LukeRobotArm/wiki/Object-Detection)
* [Troubleshooting](https://github.com/DeltaEngine/LukeRobotArm/wiki/Troubleshooting)

## Troubleshooting
If you face any problems you can head to the Troubleshooting page.
If you can't find a solution for your problem feel free to [contact us!](mailto:mohammed@deltaengine.net)
