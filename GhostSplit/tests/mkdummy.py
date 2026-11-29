# Dummy Demucs-shaped model: mix (1,2,N) -> stems (1,6,2,N) = mix * [0.5, 0.25, 0.1, 0.05, 0.06, 0.04] (sums to 1)
import onnx, numpy as np
from onnx import helper, TensorProto, numpy_helper
N = 343980
mix = helper.make_tensor_value_info("mix", TensorProto.FLOAT, [1, 2, N])
stems = helper.make_tensor_value_info("stems", TensorProto.FLOAT, [1, 6, 2, N])
axes = numpy_helper.from_array(np.array([1], dtype=np.int64), "axes")
scale = numpy_helper.from_array(np.array([0.5, 0.25, 0.1, 0.05, 0.06, 0.04], dtype=np.float32).reshape(1, 6, 1, 1), "scale")
g = helper.make_graph([helper.make_node("Unsqueeze", ["mix", "axes"], ["u"]), helper.make_node("Mul", ["u", "scale"], ["stems"])],
                      "dummy", [mix], [stems], [axes, scale])
m = helper.make_model(g, opset_imports=[helper.make_opsetid("", 17)])
m.ir_version = 8
onnx.save(m, "dummy6.onnx")
print("dummy model written: dummy6.onnx")
