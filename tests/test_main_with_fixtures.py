import pytest
from fastapi.testclient import TestClient
from sqlalchemy import create_engine
from sqlalchemy.orm import sessionmaker
from sqlalchemy.pool import StaticPool

from main_with_fixtures import app, get_session, Base, Movie, Link, Rating, Tag


# fixtura tworzy pustą bazę sqlite w pamięci, osobną dla każdego testu
# StaticPool + check_same_thread=False, bo TestClient wywołuje endpointy w innym wątku,
# a baza w pamięci istnieje tylko w ramach jednego połączenia
@pytest.fixture(scope="function")
def setup_database():
    engine = create_engine("sqlite://", connect_args={"check_same_thread": False}, poolclass=StaticPool)
    Base.metadata.create_all(engine)
    Session = sessionmaker(bind=engine)
    session = Session()
    yield session
    session.close()


# fixtura wypełnia bazę z setup_database danymi testowymi (pierwsze rekordy z plików csv)
@pytest.fixture(scope="function")
def dataset(setup_database):
    session = setup_database

    # filmy
    toy_story = Movie(id=1, title="Toy Story (1995)", genres="Adventure|Animation|Children|Comedy|Fantasy")
    jumanji = Movie(id=2, title="Jumanji (1995)", genres="Adventure|Children|Fantasy")
    grumpier_old_men = Movie(id=3, title="Grumpier Old Men (1995)", genres="Comedy|Romance")
    session.add_all([toy_story, jumanji, grumpier_old_men])
    session.commit()

    # linki - film 3 celowo nie ma linku, żeby dało się go dodać w teście POST
    session.add_all([
        Link(movie_id=1, imdb_id="0114709", tmdb_id="862"),
        Link(movie_id=2, imdb_id="0113497", tmdb_id="8844"),
    ])
    session.commit()

    # oceny
    session.add_all([
        Rating(id=1, user_id=1, movie_id=1, rating=4.0, timestamp=964982703),
        Rating(id=2, user_id=1, movie_id=3, rating=4.0, timestamp=964981247),
        Rating(id=3, user_id=5, movie_id=1, rating=4.0, timestamp=847434962),
    ])
    session.commit()

    # tagi
    session.add_all([
        Tag(id=1, user_id=336, movie_id=1, tag="pixar", timestamp=1139045764),
        Tag(id=2, user_id=474, movie_id=1, tag="pixar", timestamp=1137206825),
        Tag(id=3, user_id=62, movie_id=2, tag="fantasy", timestamp=1528843929),
    ])
    session.commit()

    yield session


# klient API, który zamiast prawdziwej bazy movies.db dostaje sesję do bazy testowej
@pytest.fixture(scope="function")
def client(setup_database):
    app.dependency_overrides[get_session] = lambda: setup_database
    yield TestClient(app)
    app.dependency_overrides.clear()


# ---------- movies ----------

def test_read_all_movies(client, dataset):
    response = client.get("/movies")
    assert response.status_code == 200
    data = response.json()
    assert len(data) == 3
    assert [movie["title"] for movie in data] == ["Toy Story (1995)", "Jumanji (1995)", "Grumpier Old Men (1995)"]
    assert data[0] == {"id": 1, "title": "Toy Story (1995)", "genres": "Adventure|Animation|Children|Comedy|Fantasy"}


def test_read_movie(client, dataset):
    response = client.get("/movies/2")
    assert response.status_code == 200
    data = response.json()
    assert data["id"] == 2
    assert data["title"] == "Jumanji (1995)"
    assert data["genres"] == "Adventure|Children|Fantasy"


def test_read_movie_not_found(client, dataset):
    response = client.get("/movies/999")
    assert response.status_code == 404
    assert response.json() == {"detail": "Nie znaleziono filmu"}


def test_create_movie(client, dataset):
    session = dataset
    new_movie = {"title": "Heat (1995)", "genres": "Action|Crime|Thriller"}
    response = client.post("/movies", json=new_movie)
    assert response.status_code == 201
    created = response.json()
    assert created["title"] == new_movie["title"]
    assert created["genres"] == new_movie["genres"]
    assert created["id"] not in [1, 2, 3]

    # nowy film jest w bazie
    movie_in_db = session.get(Movie, created["id"])
    assert movie_in_db is not None
    assert movie_in_db.title == new_movie["title"]
    assert len(session.query(Movie).all()) == 4

    # i da się go pobrać przez API
    assert client.get(f"/movies/{created['id']}").json() == created


def test_update_movie(client, dataset):
    session = dataset
    changes = {"title": "Toy Story (1995) - wersja reżyserska", "genres": "Animation"}
    response = client.put("/movies/1", json=changes)
    assert response.status_code == 200
    assert response.json() == {"id": 1, **changes}

    # zmiana jest w bazie
    movie_in_db = session.get(Movie, 1)
    assert movie_in_db.title == changes["title"]
    assert movie_in_db.genres == changes["genres"]

    # inne filmy się nie zmieniły, a liczba filmów jest ta sama
    assert session.get(Movie, 2).title == "Jumanji (1995)"
    assert len(session.query(Movie).all()) == 3


def test_update_movie_not_found(client, dataset):
    session = dataset
    response = client.put("/movies/999", json={"title": "Nie istnieje", "genres": "Drama"})
    assert response.status_code == 404
    assert response.json() == {"detail": "Nie znaleziono filmu"}
    # PUT nie może utworzyć nowego filmu
    assert session.get(Movie, 999) is None
    assert len(session.query(Movie).all()) == 3


def test_delete_movie(client, dataset):
    session = dataset
    response = client.delete("/movies/1")
    assert response.status_code == 204
    assert response.content == b""

    # filmu nie ma już w bazie ani w API
    assert session.get(Movie, 1) is None
    assert len(session.query(Movie).all()) == 2
    assert client.get("/movies/1").status_code == 404


def test_delete_movie_not_found(client, dataset):
    session = dataset
    response = client.delete("/movies/999")
    assert response.status_code == 404
    assert response.json() == {"detail": "Nie znaleziono filmu"}
    assert len(session.query(Movie).all()) == 3


# ---------- links ----------

def test_read_all_links(client, dataset):
    response = client.get("/links")
    assert response.status_code == 200
    data = response.json()
    assert len(data) == 2
    assert [link["movie_id"] for link in data] == [1, 2]
    assert data[0] == {"movie_id": 1, "imdb_id": "0114709", "tmdb_id": "862"}


def test_read_link(client, dataset):
    response = client.get("/links/2")
    assert response.status_code == 200
    data = response.json()
    assert data["movie_id"] == 2
    assert data["imdb_id"] == "0113497"
    assert data["tmdb_id"] == "8844"


def test_read_link_not_found(client, dataset):
    # film 3 istnieje, ale nie ma linku
    response = client.get("/links/3")
    assert response.status_code == 404
    assert response.json() == {"detail": "Nie znaleziono linku"}


def test_create_link(client, dataset):
    session = dataset
    new_link = {"movie_id": 3, "imdb_id": "0113228", "tmdb_id": "15602"}
    response = client.post("/links", json=new_link)
    assert response.status_code == 201
    assert response.json() == new_link

    link_in_db = session.get(Link, 3)
    assert link_in_db is not None
    assert link_in_db.imdb_id == new_link["imdb_id"]
    assert link_in_db.tmdb_id == new_link["tmdb_id"]
    assert len(session.query(Link).all()) == 3

    assert client.get("/links/3").json() == new_link


def test_update_link(client, dataset):
    session = dataset
    changes = {"imdb_id": "9999999", "tmdb_id": "12345"}
    response = client.put("/links/1", json=changes)
    assert response.status_code == 200
    assert response.json() == {"movie_id": 1, **changes}

    link_in_db = session.get(Link, 1)
    assert link_in_db.imdb_id == changes["imdb_id"]
    assert link_in_db.tmdb_id == changes["tmdb_id"]
    assert session.get(Link, 2).imdb_id == "0113497"


def test_update_link_not_found(client, dataset):
    session = dataset
    response = client.put("/links/3", json={"imdb_id": "1", "tmdb_id": "1"})
    assert response.status_code == 404
    assert response.json() == {"detail": "Nie znaleziono linku"}
    assert session.get(Link, 3) is None
    assert len(session.query(Link).all()) == 2


def test_delete_link(client, dataset):
    session = dataset
    response = client.delete("/links/1")
    assert response.status_code == 204
    assert response.content == b""

    assert session.get(Link, 1) is None
    assert len(session.query(Link).all()) == 1
    assert client.get("/links/1").status_code == 404
    # usuwamy tylko link, film zostaje
    assert session.get(Movie, 1) is not None


def test_delete_link_not_found(client, dataset):
    session = dataset
    response = client.delete("/links/999")
    assert response.status_code == 404
    assert response.json() == {"detail": "Nie znaleziono linku"}
    assert len(session.query(Link).all()) == 2


# ---------- ratings ----------

def test_read_all_ratings(client, dataset):
    response = client.get("/ratings")
    assert response.status_code == 200
    data = response.json()
    assert len(data) == 3
    assert [rating["id"] for rating in data] == [1, 2, 3]
    assert data[0] == {"id": 1, "user_id": 1, "movie_id": 1, "rating": 4.0, "timestamp": 964982703}


def test_read_rating(client, dataset):
    response = client.get("/ratings/2")
    assert response.status_code == 200
    data = response.json()
    assert data["id"] == 2
    assert data["movie_id"] == 3
    assert data["rating"] == 4.0


def test_read_rating_not_found(client, dataset):
    response = client.get("/ratings/999")
    assert response.status_code == 404
    assert response.json() == {"detail": "Nie znaleziono oceny"}


def test_create_rating(client, dataset):
    session = dataset
    new_rating = {"user_id": 7, "movie_id": 2, "rating": 3.5, "timestamp": 1106635946}
    response = client.post("/ratings", json=new_rating)
    assert response.status_code == 201
    created = response.json()
    assert created["id"] not in [1, 2, 3]
    assert created == {"id": created["id"], **new_rating}

    rating_in_db = session.get(Rating, created["id"])
    assert rating_in_db is not None
    assert rating_in_db.rating == 3.5
    assert rating_in_db.movie_id == 2
    assert len(session.query(Rating).all()) == 4


def test_update_rating(client, dataset):
    session = dataset
    changes = {"user_id": 1, "movie_id": 1, "rating": 1.5, "timestamp": 1700000000}
    response = client.put("/ratings/1", json=changes)
    assert response.status_code == 200
    assert response.json() == {"id": 1, **changes}

    rating_in_db = session.get(Rating, 1)
    assert rating_in_db.rating == 1.5
    assert rating_in_db.timestamp == 1700000000
    assert session.get(Rating, 3).rating == 4.0
    assert len(session.query(Rating).all()) == 3


def test_update_rating_not_found(client, dataset):
    session = dataset
    changes = {"user_id": 1, "movie_id": 1, "rating": 1.5, "timestamp": 1700000000}
    response = client.put("/ratings/999", json=changes)
    assert response.status_code == 404
    assert response.json() == {"detail": "Nie znaleziono oceny"}
    assert session.get(Rating, 999) is None


def test_delete_rating(client, dataset):
    session = dataset
    response = client.delete("/ratings/1")
    assert response.status_code == 204
    assert response.content == b""

    assert session.get(Rating, 1) is None
    assert len(session.query(Rating).all()) == 2
    assert client.get("/ratings/1").status_code == 404
    assert session.get(Movie, 1) is not None


def test_delete_rating_not_found(client, dataset):
    session = dataset
    response = client.delete("/ratings/999")
    assert response.status_code == 404
    assert response.json() == {"detail": "Nie znaleziono oceny"}
    assert len(session.query(Rating).all()) == 3


# ---------- tags ----------

def test_read_all_tags(client, dataset):
    response = client.get("/tags")
    assert response.status_code == 200
    data = response.json()
    assert len(data) == 3
    assert [tag["tag"] for tag in data] == ["pixar", "pixar", "fantasy"]
    assert data[2] == {"id": 3, "user_id": 62, "movie_id": 2, "tag": "fantasy", "timestamp": 1528843929}


def test_read_tag(client, dataset):
    response = client.get("/tags/3")
    assert response.status_code == 200
    data = response.json()
    assert data["id"] == 3
    assert data["tag"] == "fantasy"
    assert data["movie_id"] == 2


def test_read_tag_not_found(client, dataset):
    response = client.get("/tags/999")
    assert response.status_code == 404
    assert response.json() == {"detail": "Nie znaleziono tagu"}


def test_create_tag(client, dataset):
    session = dataset
    new_tag = {"user_id": 18, "movie_id": 3, "tag": "comedy", "timestamp": 1455051434}
    response = client.post("/tags", json=new_tag)
    assert response.status_code == 201
    created = response.json()
    assert created["id"] not in [1, 2, 3]
    assert created == {"id": created["id"], **new_tag}

    tag_in_db = session.get(Tag, created["id"])
    assert tag_in_db is not None
    assert tag_in_db.tag == "comedy"
    assert tag_in_db.movie_id == 3
    assert len(session.query(Tag).all()) == 4


def test_update_tag(client, dataset):
    session = dataset
    changes = {"user_id": 336, "movie_id": 1, "tag": "animation", "timestamp": 1700000000}
    response = client.put("/tags/1", json=changes)
    assert response.status_code == 200
    assert response.json() == {"id": 1, **changes}

    tag_in_db = session.get(Tag, 1)
    assert tag_in_db.tag == "animation"
    assert tag_in_db.timestamp == 1700000000
    assert session.get(Tag, 2).tag == "pixar"
    assert len(session.query(Tag).all()) == 3


def test_update_tag_not_found(client, dataset):
    session = dataset
    changes = {"user_id": 336, "movie_id": 1, "tag": "animation", "timestamp": 1700000000}
    response = client.put("/tags/999", json=changes)
    assert response.status_code == 404
    assert response.json() == {"detail": "Nie znaleziono tagu"}
    assert session.get(Tag, 999) is None


def test_delete_tag(client, dataset):
    session = dataset
    response = client.delete("/tags/1")
    assert response.status_code == 204
    assert response.content == b""

    assert session.get(Tag, 1) is None
    assert len(session.query(Tag).all()) == 2
    assert client.get("/tags/1").status_code == 404
    # drugi tag "pixar" do tego samego filmu został
    assert session.get(Tag, 2) is not None


def test_delete_tag_not_found(client, dataset):
    session = dataset
    response = client.delete("/tags/999")
    assert response.status_code == 404
    assert response.json() == {"detail": "Nie znaleziono tagu"}
    assert len(session.query(Tag).all()) == 3

#