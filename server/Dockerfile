FROM node:22-alpine
WORKDIR /app
COPY package.json server.js ./
ENV PORT=8787 DB_PATH=/data/rated-layouts.db
VOLUME /data
EXPOSE 8787
CMD ["node", "server.js"]
