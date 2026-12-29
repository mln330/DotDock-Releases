import unittest
from verify_physical_renderer_graph import verify

class GraphTests(unittest.TestCase):
    def entries(self):
        a=[]
        for name in ("dotdock_home.cpp","dotdock_scene.cpp","dotdock_calc.cpp","home.cpp","shell.cpp"):
            path="/repo/dotdock/current-renderer/" if name.startswith("dotdock_") else "/repo/components/wisp_shell/src/"
            a.append({"file":path+name,"arguments":["cc","-I/repo/dotdock/current-renderer/include","-I/repo/components/wisp_shell/include","-c",path+name]})
        return a

    def test_valid(self):
        self.assertEqual(verify(self.entries())["overlay_sources"],3)
    def test_missing(self):
        with self.assertRaises(ValueError): verify(self.entries()[:-1])
    def test_duplicate(self):
        a=self.entries();a.append(a[0].copy())
        with self.assertRaises(ValueError): verify(a)
    def test_old_header_order(self):
        a=self.entries();a[4]["arguments"][1:3]=reversed(a[4]["arguments"][1:3])
        with self.assertRaises(ValueError): verify(a)
    def test_old_source(self):
        a=self.entries();a[0]["file"]="/repo/components/wisp_shell/src/dotdock_home.cpp"
        with self.assertRaises(ValueError): verify(a)

if __name__=="__main__":unittest.main()
