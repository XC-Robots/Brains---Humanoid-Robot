<img width="1920" height="1080" alt="BRAINS" src="https://github.com/user-attachments/assets/f074d027-dc7e-4bc9-8251-987e74e85ca7" />

# Brains

Brains is a foot plus tall humanoid robot inspired by its namesake, a character from the movie Transformers: Dark of the Moon.
It'll use an LLM to hold actual conversations and sense and recognize its environment and be able to walk around and use its arms and move its head and mouth. Really, this robot is meant to be as accurate as possible to the movie character, obviously without the transforming part (how in the world can I have it turn into a laptop)


The purpose of this project is to build an expressive, conversational humanoid robot that can sense and react to its surroundings, hold a conversation, and walk around. The process of designing and testing this robot will help me learn key skills in AI interaction, kinematics and inverse kinematics, mechanical design, and programming.


## Design Explanation
<img width="751" height="652" alt="BrainsRender3" src="https://github.com/user-attachments/assets/4c42e393-1334-47d6-b33e-5ede508a977f" />
<img width="640" height="659" alt="BrainsRearRender" src="https://github.com/user-attachments/assets/f0f651d9-3ac7-4d2d-9c40-d9c3d7a38ecb" />


This project was designed largely to mimic the proportions and style of its movie reference. The design consists of a 3D-printed base structure and a decorative outer layer, also 3D-printed. The base houses all the components like servos and electronics, as well as provides the basic robot shape. The decorative layer is mainly a collection of panels and plates shaped to resemble the movie reference. I also chose to use fiber-optic cables with an LED at the base for a decorative glowing hair.

## Electronics Explanation

The electronics are a combination of parts I had lying around and other components to tie it together. Brains has an AI camera paired with a Raspberry Pi Zero 2W for vision and image processing, a GY- BNO085 for orientation, and an ESP32 P4 as the main logic board. The head and legs use SG90 and MG995R servos, respectively. The legs, however, are much more crucial to walking and movement and use LX-224 Serial Bus Servos.
<img width="1020" height="586" alt="Electronics" src="https://github.com/user-attachments/assets/5ac7c95a-238e-46db-8955-d910143e3900" />

## Wiring Diagram

<img width="1900" height="1450" alt="Brains_Wiring" src="https://github.com/user-attachments/assets/718cc7d1-5913-4e6d-870c-7cd2287aeb82" />





### AI Disclosure:
During this project, I used AI to assist in selecting parts and figuring out the wiring between components, as well as to write most of the firmware. AI also helped organize the Github files (didn't touch readme or journal) because I do not have much experience using Github
