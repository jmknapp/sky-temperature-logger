"""BlueZ Just Works agent. The logger has no display, so pairing has to accept itself.

Annotations on the agent methods are D-Bus signatures. They must stay real
strings, so this module does not use postponed annotation evaluation.
"""

import logging

log = logging.getLogger("skytemp")

AGENT_PATH = "/com/skytemp/Agent"


class Bluez:
    def __init__(self) -> None:
        self._bus = None
        self._manager = None
        self._exported = False
        self._registered = False

    @property
    def registered(self) -> bool:
        return self._registered

    async def start(self) -> bool:
        try:
            from dbus_fast import BusType
            from dbus_fast.aio import MessageBus
            from dbus_fast.service import ServiceInterface, method
        except ImportError:
            log.warning("dbus-fast is not installed; encrypted loggers cannot pair")
            return False

        class _Agent(ServiceInterface):
            def __init__(self) -> None:
                super().__init__("org.bluez.Agent1")

            @method()
            def Release(self) -> None:
                return None

            @method()
            def Cancel(self) -> None:
                return None

            @method()
            def RequestPinCode(self, device: "o") -> "s":
                return "000000"

            @method()
            def DisplayPinCode(self, device: "o", pincode: "s") -> None:
                return None

            @method()
            def RequestPasskey(self, device: "o") -> "u":
                return 0

            @method()
            def DisplayPasskey(self, device: "o", passkey: "u", entered: "q") -> None:
                return None

            @method()
            def RequestConfirmation(self, device: "o", passkey: "u") -> None:
                log.info("accepting pairing confirmation")
                return None

            @method()
            def RequestAuthorization(self, device: "o") -> None:
                return None

            @method()
            def AuthorizeService(self, device: "o", uuid: "s") -> None:
                return None

        try:
            if self._bus is None:
                self._bus = await MessageBus(bus_type=BusType.SYSTEM).connect()
            if not self._exported:
                self._bus.export(AGENT_PATH, _Agent())
                self._exported = True
            introspection = await self._bus.introspect("org.bluez", "/org/bluez")
            root = self._bus.get_proxy_object("org.bluez", "/org/bluez", introspection)
            self._manager = root.get_interface("org.bluez.AgentManager1")
            try:
                await self._manager.call_unregister_agent(AGENT_PATH)
            except Exception:
                pass
            await self._manager.call_register_agent(AGENT_PATH, "NoInputNoOutput")
            await self._manager.call_request_default_agent(AGENT_PATH)
            self._registered = True
            await self.power_adapters()
            log.info("pairing agent registered")
            return True
        except Exception as exc:
            log.warning("Bluetooth pairing agent is not available: %s", exc)
            return False

    async def power_adapters(self) -> bool:
        if self._bus is None:
            return False
        from dbus_fast import Variant

        paths = await self.adapter_paths()
        for path in paths:
            try:
                introspection = await self._bus.introspect("org.bluez", path)
                obj = self._bus.get_proxy_object("org.bluez", path, introspection)
                props = obj.get_interface("org.freedesktop.DBus.Properties")
                await props.call_set("org.bluez.Adapter1", "Powered", Variant("b", True))
                log.info("powered %s", path)
            except Exception as exc:
                log.warning("could not power %s: %s", path, exc)
        return bool(paths)

    async def adapter_paths(self) -> list[str]:
        if self._bus is None:
            return []
        try:
            introspection = await self._bus.introspect("org.bluez", "/")
            root = self._bus.get_proxy_object("org.bluez", "/", introspection)
            manager = root.get_interface("org.freedesktop.DBus.ObjectManager")
            objects = await manager.call_get_managed_objects()
        except Exception:
            return []
        return [path for path, ifaces in objects.items() if "org.bluez.Adapter1" in ifaces]

    async def close(self) -> None:
        if self._manager is not None and self._registered:
            try:
                await self._manager.call_unregister_agent(AGENT_PATH)
            except Exception:
                pass
        if self._bus is not None:
            self._bus.disconnect()
            self._bus = None
