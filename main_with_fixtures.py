import csv

from fastapi import Depends, FastAPI, HTTPException, status
from pydantic import BaseModel
from sqlalchemy import create_engine, select, String, Integer, Float, ForeignKey
from sqlalchemy.orm import DeclarativeBase, Mapped, mapped_column, Session

app = FastAPI()

# baza danych sqlite zapisywana w pliku movies.db
engine = create_engine("sqlite:///movies.db")


class Base(DeclarativeBase):
    pass


class Movie(Base):
    __tablename__ = "movies"

    id: Mapped[int] = mapped_column(primary_key=True)
    title: Mapped[str] = mapped_column(String)
    genres: Mapped[str] = mapped_column(String)


class Link(Base):
    __tablename__ = "links"

    movie_id: Mapped[int] = mapped_column(ForeignKey("movies.id"), primary_key=True)
    imdb_id: Mapped[str] = mapped_column(String)
    tmdb_id: Mapped[str] = mapped_column(String)


class Rating(Base):
    __tablename__ = "ratings"

    id: Mapped[int] = mapped_column(primary_key=True)
    user_id: Mapped[int] = mapped_column(Integer)
    movie_id: Mapped[int] = mapped_column(ForeignKey("movies.id"))
    rating: Mapped[float] = mapped_column(Float)
    timestamp: Mapped[int] = mapped_column(Integer)


class Tag(Base):
    __tablename__ = "tags"

    id: Mapped[int] = mapped_column(primary_key=True)
    user_id: Mapped[int] = mapped_column(Integer)
    movie_id: Mapped[int] = mapped_column(ForeignKey("movies.id"))
    tag: Mapped[str] = mapped_column(String)
    timestamp: Mapped[int] = mapped_column(Integer)


# tworzy tabele w bazie jeśli jeszcze ich nie ma
Base.metadata.create_all(engine)


# modele danych przychodzących w body requestów POST i PUT
class MovieIn(BaseModel):
    title: str
    genres: str


class LinkIn(BaseModel):
    imdb_id: str
    tmdb_id: str


# przy tworzeniu linku trzeba podać też film, w PUT film jest już w adresie
class LinkCreate(LinkIn):
    movie_id: int


class RatingIn(BaseModel):
    user_id: int
    movie_id: int
    rating: float
    timestamp: int


class TagIn(BaseModel):
    user_id: int
    movie_id: int
    tag: str
    timestamp: int


# wczytuje dane z plików csv do bazy, ale tylko jak baza jest jeszcze pusta
def load_data():
    with Session(engine) as session:
        if session.scalars(select(Movie)).first() is not None:
            print("Dane są już w bazie, nie wczytuję ich drugi raz")
            return

        with open("movies.csv", encoding="utf-8") as file:
            for row in csv.DictReader(file):
                session.add(Movie(id=int(row["movieId"]), title=row["title"], genres=row["genres"]))

        with open("links.csv", encoding="utf-8") as file:
            for row in csv.DictReader(file):
                session.add(Link(movie_id=int(row["movieId"]), imdb_id=row["imdbId"], tmdb_id=row["tmdbId"]))

        with open("ratings.csv", encoding="utf-8") as file:
            for row in csv.DictReader(file):
                session.add(Rating(user_id=int(row["userId"]), movie_id=int(row["movieId"]), rating=float(row["rating"]), timestamp=int(row["timestamp"])))

        with open("tags.csv", encoding="utf-8") as file:
            for row in csv.DictReader(file):
                session.add(Tag(user_id=int(row["userId"]), movie_id=int(row["movieId"]), tag=row["tag"], timestamp=int(row["timestamp"])))

        session.commit()
        print("Załadowano dane z plików csv do bazy")


load_data()


# każdy request dostaje swoją sesję do bazy, w testach podmieniamy ją na bazę testową
def get_session():
    with Session(engine) as session:
        yield session


def movie_to_dict(movie):
    return {"id": movie.id, "title": movie.title, "genres": movie.genres}


def link_to_dict(link):
    return {"movie_id": link.movie_id, "imdb_id": link.imdb_id, "tmdb_id": link.tmdb_id}


def rating_to_dict(rating):
    return {"id": rating.id, "user_id": rating.user_id, "movie_id": rating.movie_id, "rating": rating.rating, "timestamp": rating.timestamp}


def tag_to_dict(tag):
    return {"id": tag.id, "user_id": tag.user_id, "movie_id": tag.movie_id, "tag": tag.tag, "timestamp": tag.timestamp}


# zwraca element z bazy albo kończy request błędem 404
def get_or_404(session, model, item_id, message):
    item = session.get(model, item_id)
    if item is None:
        raise HTTPException(status_code=404, detail=message)
    return item


@app.get("/")
def root():
    return {"hello": "world"}


# ---------- movies ----------

@app.get("/movies")
def read_all_movies(session: Session = Depends(get_session)):
    movies = session.scalars(select(Movie)).all()
    return [movie_to_dict(movie) for movie in movies]


@app.get("/movies/{movie_id}")
def read_movie(movie_id: int, session: Session = Depends(get_session)):
    movie = get_or_404(session, Movie, movie_id, "Nie znaleziono filmu")
    return movie_to_dict(movie)


@app.post("/movies", status_code=status.HTTP_201_CREATED)
def create_movie(data: MovieIn, session: Session = Depends(get_session)):
    # id nadaje baza (kolejny numer po największym)
    movie = Movie(title=data.title, genres=data.genres)
    session.add(movie)
    session.commit()
    return movie_to_dict(movie)


@app.put("/movies/{movie_id}")
def update_movie(movie_id: int, data: MovieIn, session: Session = Depends(get_session)):
    movie = get_or_404(session, Movie, movie_id, "Nie znaleziono filmu")
    movie.title = data.title
    movie.genres = data.genres
    session.commit()
    return movie_to_dict(movie)


@app.delete("/movies/{movie_id}", status_code=status.HTTP_204_NO_CONTENT)
def delete_movie(movie_id: int, session: Session = Depends(get_session)):
    movie = get_or_404(session, Movie, movie_id, "Nie znaleziono filmu")
    session.delete(movie)
    session.commit()


# ---------- links ----------

@app.get("/links")
def read_all_links(session: Session = Depends(get_session)):
    links = session.scalars(select(Link)).all()
    return [link_to_dict(link) for link in links]


@app.get("/links/{movie_id}")
def read_link(movie_id: int, session: Session = Depends(get_session)):
    link = get_or_404(session, Link, movie_id, "Nie znaleziono linku")
    return link_to_dict(link)


@app.post("/links", status_code=status.HTTP_201_CREATED)
def create_link(data: LinkCreate, session: Session = Depends(get_session)):
    link = Link(movie_id=data.movie_id, imdb_id=data.imdb_id, tmdb_id=data.tmdb_id)
    session.add(link)
    session.commit()
    return link_to_dict(link)


@app.put("/links/{movie_id}")
def update_link(movie_id: int, data: LinkIn, session: Session = Depends(get_session)):
    link = get_or_404(session, Link, movie_id, "Nie znaleziono linku")
    link.imdb_id = data.imdb_id
    link.tmdb_id = data.tmdb_id
    session.commit()
    return link_to_dict(link)


@app.delete("/links/{movie_id}", status_code=status.HTTP_204_NO_CONTENT)
def delete_link(movie_id: int, session: Session = Depends(get_session)):
    link = get_or_404(session, Link, movie_id, "Nie znaleziono linku")
    session.delete(link)
    session.commit()


# ---------- ratings ----------

@app.get("/ratings")
def read_all_ratings(session: Session = Depends(get_session)):
    ratings = session.scalars(select(Rating)).all()
    return [rating_to_dict(rating) for rating in ratings]


@app.get("/ratings/{rating_id}")
def read_rating(rating_id: int, session: Session = Depends(get_session)):
    rating = get_or_404(session, Rating, rating_id, "Nie znaleziono oceny")
    return rating_to_dict(rating)


@app.post("/ratings", status_code=status.HTTP_201_CREATED)
def create_rating(data: RatingIn, session: Session = Depends(get_session)):
    rating = Rating(user_id=data.user_id, movie_id=data.movie_id, rating=data.rating, timestamp=data.timestamp)
    session.add(rating)
    session.commit()
    return rating_to_dict(rating)


@app.put("/ratings/{rating_id}")
def update_rating(rating_id: int, data: RatingIn, session: Session = Depends(get_session)):
    rating = get_or_404(session, Rating, rating_id, "Nie znaleziono oceny")
    rating.user_id = data.user_id
    rating.movie_id = data.movie_id
    rating.rating = data.rating
    rating.timestamp = data.timestamp
    session.commit()
    return rating_to_dict(rating)


@app.delete("/ratings/{rating_id}", status_code=status.HTTP_204_NO_CONTENT)
def delete_rating(rating_id: int, session: Session = Depends(get_session)):
    rating = get_or_404(session, Rating, rating_id, "Nie znaleziono oceny")
    session.delete(rating)
    session.commit()


# ---------- tags ----------

@app.get("/tags")
def read_all_tags(session: Session = Depends(get_session)):
    tags = session.scalars(select(Tag)).all()
    return [tag_to_dict(tag) for tag in tags]


@app.get("/tags/{tag_id}")
def read_tag(tag_id: int, session: Session = Depends(get_session)):
    tag = get_or_404(session, Tag, tag_id, "Nie znaleziono tagu")
    return tag_to_dict(tag)


@app.post("/tags", status_code=status.HTTP_201_CREATED)
def create_tag(data: TagIn, session: Session = Depends(get_session)):
    tag = Tag(user_id=data.user_id, movie_id=data.movie_id, tag=data.tag, timestamp=data.timestamp)
    session.add(tag)
    session.commit()
    return tag_to_dict(tag)


@app.put("/tags/{tag_id}")
def update_tag(tag_id: int, data: TagIn, session: Session = Depends(get_session)):
    tag = get_or_404(session, Tag, tag_id, "Nie znaleziono tagu")
    tag.user_id = data.user_id
    tag.movie_id = data.movie_id
    tag.tag = data.tag
    tag.timestamp = data.timestamp
    session.commit()
    return tag_to_dict(tag)


@app.delete("/tags/{tag_id}", status_code=status.HTTP_204_NO_CONTENT)
def delete_tag(tag_id: int, session: Session = Depends(get_session)):
    tag = get_or_404(session, Tag, tag_id, "Nie znaleziono tagu")
    session.delete(tag)
    session.commit()

#