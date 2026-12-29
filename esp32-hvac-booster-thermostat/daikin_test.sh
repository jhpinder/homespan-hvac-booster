# Needs ../daikin.env, which Git ignores, with DAIKIN_API_KEY, DAIKIN_INTEGRATOR_TOKEN, DAIKIN_EMAIL and DAIKIN_DEVICE_ID
. "$(dirname "$0")/../daikin.env"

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
