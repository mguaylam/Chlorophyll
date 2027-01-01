"""Starts a real OpenCARWINGS, with one car, behind the rule that docs/radio-gateway.md gives to the owner: CARWINGS only
over HTTPS and with the key of the car. Runs in the container of that project, started by play_the_unit.py."""

import os
import sys
from pathlib import Path

os.chdir("/app")
sys.path[:0] = ["/app", "/tmp/own"]
Path("/tmp/own").mkdir(exist_ok=True)
example = Path("carwings/settings.example.py").read_text()
Path("carwings/settings.py").write_text(
    example
    + """
ALLOWED_HOSTS = ["*"]
DATABASES = {"default": {"ENGINE": "django.db.backends.sqlite3", "NAME": "/tmp/own/db.sqlite3"}}
CHANNEL_LAYERS = {"default": {"BACKEND": "channels.layers.InMemoryChannelLayer"}}
MIDDLEWARE = ["only_with_the_key.only_with_the_key", *MIDDLEWARE]
"""
)
Path("/tmp/own/only_with_the_key.py").write_text(
    """
import os
from django.http import HttpResponse

def only_with_the_key(next_step):
    def check(request):
        if request.headers.get("Authorization") != "Bearer " + os.environ["CAR_KEY"]:
            return HttpResponse("no key", status=401)
        return next_step(request)
    return check
"""
)
os.environ["DJANGO_SETTINGS_MODULE"] = "carwings.settings"
os.environ.setdefault("REDIS_HOST", "")

import django  # noqa: E402

django.setup()

from django.core.management import call_command  # noqa: E402

call_command("migrate", verbosity=0)

from db.models import Car, EVInfo, LocationInfo, TCUConfiguration, User  # noqa: E402

from tculink.utils.password_hash import password_hash  # noqa: E402

owner = User.objects.create_user("driver", "driver@example.com", "not used", tcu_pass_hash=password_hash("car-login"))
Car.objects.create(vin=os.environ["CAR_VIN"], tcu_model="123456789012", tcu_serial="NAVI00000001", sms_config={}, owner=owner,
                   tcu_configuration=TCUConfiguration.objects.create(), location=LocationInfo.objects.create(),
                   ev_info=EVInfo.objects.create())  # fmt: skip

from daphne.cli import CommandLineInterface  # noqa: E402

sys.argv = ["daphne", "-e", "ssl:8443:privateKey=/test/broker.key:certKey=/test/broker.pem", "--access-log", "-",
            "carwings.asgi:application"]  # fmt: skip
print("server ready", flush=True)
CommandLineInterface.entrypoint()
