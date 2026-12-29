import json
import unittest
from perf_report import parse,summarize

def row(i=0,free=80000,**changes):
    data={"fps":15.0,"cpu":18,"flush_ms":9.3,"frames":i,"heap_internal_free":free,
          "heap_large_free":3000000,"wisp_fps":15.0,"wisp_ms":42.0}
    data.update(changes)
    return "I (0) WISP_PERF "+json.dumps(data)
class TestPerf(unittest.TestCase):
    def test_full_valid(self):
        a,n=parse([row(i) for i in range(12)])
        t=summarize(a,n,"idle")
        self.assertEqual(t["state"],"sample_floor_met")
        self.assertEqual(t["observed_internal_min_bytes"],80000)
    def test_low_floor(self):
        a,n=parse([row(i,35000 if i==5 else 80000) for i in range(12)])
        self.assertEqual(summarize(a,n)["state"],"attention")
    def test_reset(self):
        a,n=parse([row(i) for i in [0,1,2,3,0,1,2,3,4,5,6,7]])
        self.assertEqual(summarize(a,n)["state"],"attention")
    def test_missing_incomplete(self):
        a,n=parse([row(1)])
        self.assertEqual(summarize(a,n)["state"],"incomplete")
    def test_malformed(self):
        for malformed in ["WISP_PERF {}",row(cpu=True),row(cpu=101),row(fps=float("nan")),row(free=0)]:
            a,n=parse([row(i) for i in range(12)]+[malformed])
            self.assertEqual(n,1)
            self.assertEqual(summarize(a,n)["state"],"incomplete")
    def test_ignores_unrelated_and_extra_private_fields(self):
        a,n=parse(["not a diagnostic",row(0,secret="synthetic-only")])
        self.assertNotIn("secret",a[0]);self.assertEqual(n,0)
if __name__=="__main__":unittest.main()
