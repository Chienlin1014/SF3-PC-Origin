"""What the converter has to tell the player, in the language the program speaks (it sets SF3_UI)."""
import os


def say(chinese, japanese):
    return japanese if os.environ.get('SF3_UI') == 'ja' else chinese
