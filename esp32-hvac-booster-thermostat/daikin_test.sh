export DAIKIN_API_KEY="xRlFhz6VeDagdprV7PKRK3r6zCS5aQGR2EDgva7r"
export DAIKIN_INTEGRATOR_TOKEN="eyJjdHkiOiJKV1QiLCJlbmMiOiJBMjU2R0NNIiwiYWxnIjoiUlNBLU9BRVAifQ.MhTRePW3XHrUOKg1d8HaSFh5tBo8ixQAZJMD1SxcICNW6KXm5vDHLU-KZMUHFqi9RJsx5RnGYtWhe_y21RvDyvIfP21XIGYuUEpqcnZLnOirzSV8rTB0jDFI3lCP_W64mnzBgNCwr3EzdIsV0zJY_fj0QsKorhHaqP2fwBMM0t3i7KF3KpLk8k3VVyoEkgmQKkTt5Z8F4aG0A9qJ6NHEA28xtR74a1lwRD8G_raL6qxJbIYRDLlrfzgJeQUkx1u8Tt7JX3OlViUarOltSwsTcIQgpx5-kVNMKZRuz2e7bwbLHBFu3Lkvq8B89pkJZOFIelrGWRgKM-e9X4qLBoMabg.2nksjrdSAgyovIfO.78EAeAm_D0HVLk7KvtJgHi1A0cmxAh-Gb5NBxlX_MFaWtb0raItYGkXLvcenzIlS9a8xLVmCB6HBqz0COOqixMrrsrRIjBdO3LOT4FRRqsnru4nEi8T-ytwrxQ1agSXoUwdatWDQ8ji33az8qUbdHYtkmHD_sS5aDhyCZwzxpLXGxsh9X_YC8Wfjzb8PjhreJRA02WoO32JmyxCQJwa8jtoSMzwgBI_0jMPyfgoh_zNCSA-sknRjCRrclulERk_tK9-ertgi1l5NrH9VXUscA3eLUIlwatUlp6n89bZRxKdsFq9RkSJ7mahrvvk5jfxjTVCEd9ckSNHApV5fQfMyCfYVuBA8zZpfqepIeXhf8HHyteMNBsqvsaF0OMTnLYkAiCkAkLJH5vE765yKpDn1_OxthIWN8IKCQ6p2-kmaiTDpJduDyK_bo7tdgAm9rmHaxeHT0n0msVOwpYRYKvPLabNko5sAsEV98NiuH8IFL0KnhNrzHG03U1x1MyOiIEUaNKWAVd71O-TqBJnd95pIa_kUyjOYVmENpJV4psd1AJN7KL_T21GnNK5uxoyvR_0aGV1c5Dlq9MSDvqMxIpQFrUa7YCqSmUZd5qSawb2kAamssTkEsWaZjsj3mx1QMfWBjkyihDxYGaDyd39rgElGFpeo7_HdzUald8sqJrSQAE81UUba6Xldxupb_MkT8iwoS4x0JfeyYCM5jQk36vd-87g5RUg8VYbv39kMGAHw1gDNfwvhGk0i9byxAIkD6bYLFZ3505NrLoAbCaXIDB9gApwcNJfxdqtJDZQtO06Qogm_JqKQTmXtWDmiJPja38XSMOR89eM51jJOJ4nQmw4NXtO1pyp9RnO-3tKIJnbYFwje1AA7T0H9WHPrT4g8rQHo3YwAApLzs7zX4ZeJU5wdlr7giwO6P7obdUcBPQOlKS8y2sQnvFDTXElJwqw314bclvbISJALsrUI2vejkkmIeAcM90WWgoSVNX47tq1NWr8sijbZoXoZ8Ff_4A7Rj5lH2F7fRNnJDPINpnb0uxRpjNtWtxvyHVKNluYkZKTLqj_1r435ISUFP1OL8LaPIjozJzD0fLMQYnyl9qI0Dk3vBiuf303d0TljTJbCfAdrGxMMr5rBL0pjLwYfgHmksjwIpVi72BXUSkEw8UFyInWJkjYhWxDfkAmLqxOBH81GozzdGY3o8117Axy6D8WEXASyG8nFzrpjS0a3ckfscymwGoEGjv7KYFJnzkX7Gd1YUi2_tkYuYOE3khjjiBhAdlsfpuGMW77QmkFoy7v0yYlCcIsDW7P0ufmRmZOODe-HIEbZynubXu6msL1OtQ.Z6RjBl-wjXAnDWBqkzps_g"
export DAIKIN_EMAIL="jhpinder@gmail.com"
export DAIKIN_DEVICE_ID="fbb324f0-4674-11ed-a63e-5ff63f49d26a"


curl -s -X POST "https://integrator-api.daikinskyport.com/v1/token" \
  -H "x-api-key: $DAIKIN_API_KEY" \
  -H "Content-Type: application/json" \
  -d "{\"email\":\"$DAIKIN_EMAIL\",\"integratorToken\":\"$DAIKIN_INTEGRATOR_TOKEN\"}" \
| tee /tmp/daikin_token.json
export DAIKIN_ACCESS_TOKEN=$(jq -r '.accessToken' /tmp/daikin_token.json)
# echo "Access: $DAIKIN_ACCESS_TOKEN"

# curl -s -X GET "https://integrator-api.daikinskyport.com/v1/devices/" \
#   -H "Authorization: Bearer $DAIKIN_ACCESS_TOKEN" \
#   -H "x-api-key: $DAIKIN_API_KEY" | jq

curl -s -X GET "https://integrator-api.daikinskyport.com/v1/devices/$DAIKIN_DEVICE_ID" \
  -H "Authorization: Bearer $DAIKIN_ACCESS_TOKEN" \
  -H "x-api-key: $DAIKIN_API_KEY" | jq

cat > /tmp/mode_setpoints.json <<'JSON'
{
  "mode": 2,
  "coolSetpoint": 22.2,
  "heatSetpoint": 18.9
}
JSON

curl --location --request PUT \
  "https://integrator-api.daikinskyport.com/v1/devices/$DAIKIN_DEVICE_ID/msp" \
  -H "Authorization: Bearer $DAIKIN_ACCESS_TOKEN" \
  -H "x-api-key: $DAIKIN_API_KEY" \
  -H "Content-Type: application/json" \
  --data-binary @/tmp/mode_setpoints.json
